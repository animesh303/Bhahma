# 05 AWS mode and multi-account containers: requirements

Prefix `CONT`. Milestones: M1 (isolation spike), M4 (feature). Constraints: C5, C6.

This spec also owns the **AWS mode master switch** and **AWS profile discovery**, which specs 06–08 depend on.

### CONT-R1 AWS mode master switch
AWS mode SHALL be off by default. WHILE it is off, the browser SHALL:
- load no AWS UI, providers or component-extension scripts
- start no subprocesses
- read nothing from `~/.aws`

- AC1: A fresh profile shows no AWS UI.
- AC2: With the switch off, process count and the netlog are identical to a build without the AWS code (browser test asserts nothing is registered).

### CONT-R2 Profile discovery
WHERE AWS mode is on, the browser SHALL read `%USERPROFILE%\.aws\config`, or the file named by `AWS_CONFIG_FILE`, and list profiles. Each profile records:
- name
- type (`sso` / `sso-session`, `role_arn` + `source_profile`, `credential_process`, or static keys)
- region
- account ID (from `sso_account_id`, or parsed from `role_arn`)
- role name
- the optional `bhahma_env` and `bhahma_color` keys

- AC1: Parser unit tests cover every profile type, `[default]`, `[profile x]`, `[sso-session y]`, comments, and inline whitespace.
- AC2: The config file is re-read when it changes, detected through a file watcher that runs only while AWS UI is open.
- AC5: Profiles that exist only in the shared credentials file (`%USERPROFILE%\.aws\credentials` or `AWS_SHARED_CREDENTIALS_FILE`), such as keys copied from the AWS access portal, are listed too. Bhahma never opens that file: it asks the AWS CLI for the names (`aws configure list-profiles`), and only when the file's size or modified time changes. Their credentials come from the CLI at sign-in like any other profile's.
- AC6: Profiles added while Bhahma runs show up without a restart: the palette re-reads them each time it opens, and bhahma://settings/aws each time it loads.

### CONT-R3 Container tabs
WHERE AWS mode is on, the user SHALL be able to open a tab in a **container** bound to an AWS profile. All of that tab's storage is isolated from normal tabs and from other containers: cookies, localStorage, IndexedDB, cache and service workers.
- AC1: A cookie set on `.aws.amazon.com` in container A is not visible in container B or in a normal tab (browser test).
- AC2: Links opened from a container tab (new tab or window, middle-click, `window.open`) stay in the same container.
- AC3: Cross-site navigations inside a container tab stay in the container.

### CONT-R4 Persistent container sessions
Container storage SHALL persist across browser restarts, and session restore SHALL reopen container tabs in their containers.
- AC1: Restart. Restored tabs keep their container and stay signed in (while the AWS session is still valid).

### CONT-R5 One-click console sign-in
WHEN the user picks "Open console" for a profile THEN the browser SHALL get temporary credentials through AWS CLI v2 (`aws configure export-credentials --profile <p> --format process`), exchange them at the AWS federation endpoint for a sign-in token, and open the console in that profile's container.
- AC1: Works for SSO and assume-role profiles.
- AC2: If the SSO session has expired, it offers "Run aws sso login" and retries once that finishes.
- AC3: Credentials and the sign-in token never appear in history, logs, crash keys or on disk (C5). A browser test asserts the history has no `federation` URLs.
- AC4: Static-key profiles show a clear "not supported for console sign-in" message. Federation needs temporary credentials obtained through `sts get-federation-token`, which is a later enhancement.

### CONT-R6 Account identity indicators
Every container tab SHALL show:
- a colour band in the tab rail and strip (from `bhahma_color`, or a stable hash of the account ID)
- an omnibox chip with **profile · account ID · role · region**

- AC1: The region comes from the console URL (subdomain `<region>.console.aws.amazon.com` or the `region=` query) and updates when you navigate.
- AC2: The chip is readable by screen readers through its accessible name.
- AC3: A container tab's title in the tab rail and strip starts with its account name and region ("<account name> · <region> · <page title>"), so consoles with the same page title can be told apart. The account name is the container's name from bhahma://settings/aws if set, else the account name or alias the console header showed in that container, else the profile. A trailing " | <region>" in the page title is dropped.

### CONT-R7 Container management
WHERE AWS mode is on, `bhahma://settings/aws` SHALL list the containers, including those opened from the access portal (CONT-R9). For each one the user can name it (the name its tabs show), clear its data, change its colour or delete it. "Delete" removes the container's storage partition from disk.
- AC1: Deleting a container removes its partition directory.

### CONT-R8 Isolation fallback
IF the isolation spike (CONT-T1) shows that per-tab storage partitions cannot meet CONT-R3 AC2/AC3 THEN containers SHALL be implemented as lightweight per-profile browser windows, one Chrome profile per AWS profile, created on demand. CONT-R5 to CONT-R7 behave the same.
- AC1: The decision is recorded in design.md and CHANGELOG.

### CONT-R9 Access portal sign-in
WHERE AWS mode is on, WHEN a console opened from the AWS access portal (IAM Identity Center) in a normal tab is about to sign in THEN the browser SHALL open that sign-in in a container for the portal's account and role instead, with no AWS CLI profile needed.
- AC1: The portal console link (`*.awsapps.com` or `*.app.aws`, with `account_id` and `role_name`) names the role. The federation sign-in link (`signin.aws.amazon.com/federation?Action=login&SigninToken=…`) is stopped before its request is sent, and the same link opens in the role's container. The one-time token is used once, in the container, and the portal tab closes.
- AC2: Each account and role gets its own container, so several stay signed in together. A CLI profile with the same account and role shares its container. Otherwise the container is named `<account>/<role>` and its band, chip and guardrails use that account and role.
- AC3: Bhahma never stores the token or the portal's own sign-in.
- AC4: With AWS mode off, or in a container tab, the portal works as in any browser.
