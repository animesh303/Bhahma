# 07 AWS side panel: requirements

Prefix `PANEL`. Milestone M5. Depends on: CONT-R1, CONT-R2, CONT-T5 (CLI runner). Constraints: C5, C6.

### PANEL-R1 AWS side panel entry
WHERE AWS mode is on, the side panel SHALL offer an "AWS" entry with three tabs: Logs, CLI and Cost. Its profile and region selectors default to the active tab's container.
- AC1: Nothing in the panel (WebUI renderer, subprocesses) is created until the panel is opened.
- AC2: Closing the panel ends every subprocess the panel started within 2 s.

### PANEL-R2 CLI runner
The CLI tab SHALL run `aws <args>` with the selected profile and region, streaming stdout and stderr live.
- AC1: Arguments are tokenised by the panel and passed as argv. The input is never passed to a shell (C5).
- AC2: The program is always `aws` resolved on `PATH`. Input that starts with any other program is rejected.
- AC3: The user can cancel a running command, and it is killed within 1 s.
- AC4: A per-container command history of the last 50 commands is stored in prefs, with credential-looking arguments redacted.
- AC5: Output is capped at 5 MB per run, with a truncation notice.

### PANEL-R3 CloudWatch log tail
The Logs tab SHALL let the user pick a log group (with autocomplete from `aws logs describe-log-groups`) and stream it live through `aws logs tail <group> --follow --format short`. It has an optional filter pattern and a `--since` choice.
- AC1: New lines appear within 2 s of being emitted (the CLI's polling cadence).
- AC2: Pause, resume and clear all work. The buffer is a ring of 10,000 lines, so memory is bounded.
- AC3: The tail stops when the panel closes or the tab switches profile.

### PANEL-R4 Cost glance
The Cost tab SHALL show month-to-date and forecast-to-month-end unblended cost, and the top 5 services, for the selected profile's account. The data comes from `aws ce get-cost-and-usage` and `get-cost-forecast`.
- AC1: Results are cached for 6 hours per account. A manual "Refresh" shows a note that each Cost Explorer API call is billed.
- AC2: Access-denied errors show "This role lacks ce:GetCostAndUsage", not a raw error dump.

### PANEL-R5 CLI availability
IF AWS CLI v2 is not found on `PATH`, or the found version is below 2.0, THEN every panel tab SHALL show install instructions in place of the tool.
- AC1: A browser test with an empty PATH shows the instructions.
