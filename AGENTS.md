# Development guidance

Define a reproducible acceptance check and inspect the last working state before changing code. Challenge assumptions that materially affect cost, reliability or scope. After two failed attempts, reassess the cause and choose a discriminating test.

Simulate relevant retries, duplicate events, destination selection and restart recovery without live charges or physical actuation. Distinguish simulated results from hardware verification.

Use bounded implementation for routine work and deeper independent review for consequential changes. Keep existing project notes current with decisions, tests, remaining uncertainty and next steps. Use project-feedback when available. Keep timing data in authorized private notes only.

Compare the latest five verified tasks with the preceding five of similar type and scope in the same project. Use accepted tasks per active development hour, excluding idle time and external waits. Require reliable active time and acceptance records for both groups. Never infer effort from commit timestamps or message counts. If the rate falls by at least 20%, report both rates, the percentage, likely cause with evidence, and one corrective experiment. Suppress repeats until recovery or meaningful new evidence. With insufficient data, collect a baseline and make no percentage claim.
