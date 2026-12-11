# 08 AWS guardrails: requirements

Prefix `GUARD`. Milestone M4. Depends on: CONT-R2, CONT-R6, PANEL-R2.

### GUARD-R1 Environment classification
Each AWS profile SHALL be classified as `prod`, `staging`, `dev` or `unknown`. The rules apply in order:
1. A `bhahma_env` key in `~/.aws/config`.
2. User-defined regex rules on the profile name or account ID, from `bhahma://settings/aws`. The defaults are `prod|prd|live` → prod and `stag|stg|uat` → staging.
3. Otherwise, `unknown`.

- AC1: Unit tests cover the order of precedence and the default regexes.

### GUARD-R2 Prod visual signal
WHILE the active tab is a container tab for a `prod` profile, the browser SHALL:
- tint the window frame and the active tab's colour band red
- show "PROD" in the account chip

- AC1: The tint uses the theme-aware colour ID `kColorBhahmaProdFrame` and stays visible with any CWS theme, with a contrast check of at least 3:1 against the frame.
- AC2: Staging gets an amber tint. Dev and unknown get no tint.

### GUARD-R3 Destructive console action confirmation
WHERE guardrails are enabled (on by default within AWS mode), WHEN a container tab for a `prod` profile shows an AWS console confirmation dialog for a destructive action THEN the browser SHALL add a banner naming the account, profile and region. The dialog's final confirm button stays disabled until the user types the profile name.
- Destructive actions are detected by the confirm button's label matching `Delete|Terminate|Stop|Detach|Remove|Purge|Disable|Deregister|Revoke` inside a `[role=dialog]`.
- AC1: Works on a fixture page that mimics the console dialog structure (browser test).
- AC2: If detection fails because the console's markup changed, the page still works normally. Guardrails fail open for usability but log a local-only diagnostic visible in `bhahma://settings/aws`.

### GUARD-R4 CLI mutating-command confirmation
WHEN the CLI runner is asked to run a mutating command against a `prod` profile THEN it SHALL ask for confirmation, naming the account and command, before it starts the process.
- A command counts as mutating when its operation name starts with `delete`, `terminate`, `put`, `update`, `remove`, `create`, `modify`, `stop`, `reboot`, `detach`, `disassociate`, `revoke`, `purge`, `deploy` or `execute`. Any `s3 rm`, `s3 mv`, `s3 rb` or `s3 sync --delete` also counts. `... help` never counts.
- AC1: Unit tests over a table of commands → mutating yes/no.
- AC2: A browser test shows that confirmation is required for prod and not for dev.

### GUARD-R5 Container-account mismatch warning
IF a console page in a container tab shows an account ID that differs from the container's profile account (read from the console's account menu) THEN the browser SHALL show an infobar "This tab is signed in to account X, but the container is for Y".
- AC1: A fixture-page browser test.
