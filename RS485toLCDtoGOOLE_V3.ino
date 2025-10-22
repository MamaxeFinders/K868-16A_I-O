// ESP32-WROOM-DA-Module

#include <HardwareSerial.h>
#include <LiquidCrystal_I2C.h>
#include <WiFi.h>
#include <WiFiManager.h>     // https://github.com/tzapu/WiFiManager
#include <WiFiClientSecure.h>
#include <HTTPClient.h>

// ------------------ Google Apps Script ------------------
String GOOGLE_SCRIPT_ID = "AKfycbziCv5KrLd04WmRT_k1B10jjVmOscfB7w6_DkPbByOzOITigoVcK06lYO42ExSkvbdJ";

// ------------------ WiFiManager instance ----------------
WiFiManager wm;

// ------------------ WiFi self-heal knobs ----------------
#define WIFI_RETRY_MS               15000UL    // try reconnect every 15s
#define WIFI_OFFLINE_RESTART_MS    900000UL    // escalate after 15min offline (portal->reboot)

static uint32_t _lastWifiAttempt = 0;
static uint32_t _wifiOfflineSince = 0;

// ------------------ Other settings ----------------------
#define CONNECTION_RETRY_DELAY 2000UL          // Your loop retry delay (2s)

// RS485 setup with ESP32 (RX only)
HardwareSerial RS485Serial_1(1); // UART1
HardwareSerial RS485Serial_2(2) ;// UART2

// Initialize the LCD (16x2)
LiquidCrystal_I2C lcd(0x27, 16, 2);
String message = "Pas de message";

// ------------------ Forward declarations ----------------
void DesplyMessage(String messageRS485);
bool isConnectedToInternet();
String Send_Data_to_Google(String Message_to_http);
String Get_Data_from_Google(String Message_to_http);
void wifiSelfHealTick();

// ------------------ Setup -------------------------------
void setup() {
  pinMode(0, INPUT_PULLUP);           // BOOT/0 as user button (active LOW)
  Serial.begin(115200);
  delay(100);

  // RS485: RX only on pins 16 and 17
  RS485Serial_1.begin(9600, SERIAL_8N1, 16, -1);
  RS485Serial_2.begin(9600, SERIAL_8N1, 17, -1);

  // LCD init
  lcd.init();
  lcd.backlight();
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("START           ");

  // ---- WiFi / WiFiManager configuration ----
  WiFi.setSleep(false);               // reduce flakiness on some routers

  wm.setWiFiAutoReconnect(true);      // keep STA trying in background
  wm.setCleanConnect(true);           // disconnect before new connect
  wm.setConnectRetries(3);            // quick burst per attempt
  wm.setConfigPortalTimeout(120);     // portal auto-closes after 2 min

  // First connect (allow portal if no creds). Don't block forever.
  lcd.setCursor(0, 1);
  lcd.print("WiFi connect... ");

  bool connected = wm.autoConnect("SYSTEM_Lavage");
  if (!connected) {
    Serial.println("[WiFi] First connect failed; self-heal will keep trying.");
    lcd.setCursor(0, 1);
    lcd.print("WiFi pending... ");
  } else {
    Serial.print("[WiFi] Connected. IP: ");
    Serial.println(WiFi.localIP());
    lcd.setCursor(0, 1);
    lcd.print("WiFi OK         ");
  }
}

// ------------------ Main loop ---------------------------
void loop() {
  // Always run the self-heal tick
  wifiSelfHealTick();

  // ---- Press & hold BOOT/0 to check and optionally reset ----
  if (!digitalRead(0)) {  // pressed
    lcd.clear();
    lcd.setCursor(0, 1);
    Serial.println(message);

    if (WiFi.status() == WL_CONNECTED) {
      if (isConnectedToInternet()) {
        lcd.print("WIFI OK NET OK "); Serial.println("WIFI OK NET OK");
      } else {
        lcd.print("WIFI OK NET NOK"); Serial.println("WIFI OK NET NOK");
      }
    } else {
      lcd.print("WIFI NOK NET NOK"); Serial.println("WIFI NOK NET NOK");
    }

    lcd.setCursor(0, 0);
    lcd.print("Reset dans 3 sec");
    delay(3000);

    if (!digitalRead(0)) {  // still pressed after 3s -> clear creds & restart
      lcd.clear();
      lcd.setCursor(0, 0); lcd.print("     RESET      ");
      delay(500);
      wm.resetSettings();
      ESP.restart();
    }
  }
  // ---- RS485 reads (simple, blocking until '\n' or timeout) ----
  else if (RS485Serial_1.available()) {
    message = RS485Serial_1.readStringUntil('\n');
    Serial.print("Received S1: "); Serial.println(message);
    DesplyMessage(message);
  } else if (RS485Serial_2.available()) {
    message = RS485Serial_2.readStringUntil('\n');
    Serial.print("Received S2: "); Serial.println(message);
    DesplyMessage(message);
  }

  // ---- Periodic LCD status + clear message ----
  static unsigned long lastLCDTime = 0;
  if (millis() - lastLCDTime >= 20000UL) {
    lcd.clear();
    message = "Pas de message";
    lastLCDTime = millis();
    lcd.setCursor(0, 1);
    if (WiFi.status() == WL_CONNECTED) {
      if (isConnectedToInternet()) {
        lcd.print("WIFI OK NET OK ");
        Serial.println("WIFI OK NET OK");
      } else {
        lcd.print("WIFI OK NET NOK");
        Serial.println("WIFI OK NET NOK");
      }
    } else {
      lcd.print("WIFI NOK NET NOK");
      Serial.println("WIFI NOK NET NOK");
    }
  }

  delay(10);
}

// ------------------ Your existing functions ------------------

void DesplyMessage(String messageRS485){
  lcd.setCursor(0, 0);
  lcd.print("CAISSE");
  if (messageRS485.startsWith("G:")) {            // PIN CAISSE to Google
    messageRS485.remove(0, 2);
    Send_Data_to_Google(messageRS485);
  } else if (messageRS485.startsWith("1:")) {
    lcd.setCursor(7, 0); lcd.print("1");
  } else if (messageRS485.startsWith("2:")) {
    lcd.setCursor(9, 0); lcd.print("2");
  } else if (messageRS485.startsWith("3:")) {
    lcd.setCursor(11, 0); lcd.print("3");
  } else if (messageRS485.startsWith("4:")) {
    lcd.setCursor(13, 0); lcd.print("4");
  }
}

bool isConnectedToInternet() {
  // Use a lightweight endpoint; keep your approach but ensure cleanup on all paths
  HTTPClient http;
  bool ok = false;

  if (http.begin("http://www.google.com")) {
    int httpCode = http.GET();
    if (httpCode > 0) {
      Serial.printf("[HTTP] GET... code: %d\n", httpCode);
      ok = (httpCode == 200 || httpCode == 204 || httpCode == 301 || httpCode == 302);
    } else {
      Serial.printf("[HTTP] GET... failed, error: %s\n", http.errorToString(httpCode).c_str());
    }
    http.end(); // ALWAYS cleanup
  }
  return ok;
}

// ---- SEND DATA TO GOOGLE (HTTPS; robust cleanup) ---- //
String Send_Data_to_Google(String Message_to_http) {
  String urlFinal = "https://script.google.com/macros/s/" + GOOGLE_SCRIPT_ID + "/exec?" + Message_to_http;
  Serial.print("POST data to spreadsheet: ");
  Serial.println(urlFinal);

  WiFiClientSecure client;
  client.setInsecure();                      // quick fix; for production set proper root CA
  client.setTimeout(15000);

  HTTPClient http;
  http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);

  String payload;
  if (http.begin(client, urlFinal)) {
    int httpCode = http.GET();
    Serial.print("HTTP Status Code: ");
    Serial.println(httpCode);
    if (httpCode > 0) {
      payload = http.getString();
    }
    http.end();                               // ALWAYS cleanup
  } else {
    payload = "HTTP begin failed";
  }
  return payload;
}

// ---- GET DATA FROM GOOGLE (HTTPS; robust cleanup) ---- //
String Get_Data_from_Google(String Message_to_http) {  // Not used here
  String url = "https://script.google.com/macros/s/" + GOOGLE_SCRIPT_ID + "/exec?" + Message_to_http;
  Serial.print("Making a request from URL: ");
  Serial.println(url);

  WiFiClientSecure client;
  client.setInsecure();
  client.setTimeout(15000);

  HTTPClient http;
  http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);

  String payload;
  if (http.begin(client, url)) {
    int httpCode = http.GET();
    if (httpCode > 0) {
      payload = http.getString();
    } else {
      Serial.println("Error on HTTP request");
      payload = "HTTP error: " + String(httpCode);
    }
    http.end();                               // ALWAYS cleanup
  } else {
    payload = "HTTP begin failed";
  }
  return payload;
}

// ------------------ WiFiManager-only self-heal ------------------
void wifiSelfHealTick() {
  if (WiFi.status() == WL_CONNECTED) {
    _wifiOfflineSince = 0;      // back online, clear timer
    return;
  }

  // mark the start of the offline period
  if (_wifiOfflineSince == 0) _wifiOfflineSince = millis();

  // Silent reconnect try (no portal) every WIFI_RETRY_MS using stored creds
  if (millis() - _lastWifiAttempt >= WIFI_RETRY_MS) {
    _lastWifiAttempt = millis();
    // Use WiFiManager to reconnect quickly without starting a portal
    wm.setEnableConfigPortal(false);          // only try stored creds
    wm.autoConnect();                         // quick, returns fast
    Serial.println("[WiFi] autoConnect() tick");
  }

  // Escalation: offline too long -> allow portal briefly, else reboot
  if (millis() - _wifiOfflineSince > WIFI_OFFLINE_RESTART_MS) {
    Serial.println("[WiFi] Offline too long: opening portal 60s");
    wm.setEnableConfigPortal(true);           // allow fixing SSID/password
    wm.setConfigPortalTimeout(60);            // 60s window
    bool recovered = wm.startConfigPortal("ESP32_RS485_AP"); // blocks up to 60s
    if (!recovered) {
      Serial.println("[WiFi] Portal expired; restarting ESP");
      ESP.restart();                          // last-resort to clear WiFi state
    }
    _wifiOfflineSince = 0;                    // reset timer after portal or restart
  }
}
