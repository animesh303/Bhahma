# 05 AWS mode and containers: tasks

### CONT-T1 Spike: fixed storage partitions for regular tabs
Build a throwaway browser test that opens a tab in a fixed partition, navigates cross-site, opens a popup and restarts. Record the findings in design.md and ADR 0002.
- Satisfies: CONT-R3, CONT-R8
- Proof: The spike write-up with a pass or fail for each AC, and the go/fallback decision.

### CONT-T2 Add the AWS mode pref, gate service and settings toggle
- Satisfies: CONT-R1
- Proof: The `AwsModeOff*` browser test: no services, scripts or providers are registered.

### CONT-T3 Write aws_config_parser with unit tests
- Satisfies: CONT-R2
- Proof: `bhahma_unittests --gtest_filter=AwsConfigParser*`.

### CONT-T4 Add AwsProfileService with a file watcher while observed
- Satisfies: CONT-R2
- Proof: A unit test with a temp config file and a modify-then-reload check.

### CONT-T5 Write AwsCliRunner (argv spawn, streaming, cancel, timeout)
- Satisfies: CONT-R5, PANEL-R2
- Proof: Unit tests using a fake `aws` exe stub that echoes its args.

### CONT-T6 Add ContainerService, the tab helper and the navigate-inherit hook
- Satisfies: CONT-R3
- Proof: `Containers*` browser tests for AC1–AC3.

### CONT-T7 Restore container tabs with session restore
- Satisfies: CONT-R4
- Proof: The `ContainersRestore*` browser test (PRE_ test plus the restart test).

### CONT-T8 Build the console sign-in flow
- Satisfies: CONT-R5
- Proof: A browser test with the fake CLI and an embedded test server mocking federation, plus the history assertion. A manual check against a real SSO profile.

### CONT-T9 Add the colour band and omnibox account chip
- Satisfies: CONT-R6
- Proof: The `AccountChip*` browser test (region parsing from URLs), plus an accessibility-name check.

### CONT-T10 Build container management in bhahma://settings/aws
- Satisfies: CONT-R7
- Proof: A browser test where deleting a container removes its partition dir.

### CONT-T11 Open access portal sign-ins in containers; label container tabs
- Satisfies: CONT-R9, CONT-R6
- Proof: PortalSignInBrowserTest (portal, federation endpoint and console on a local HTTPS server: two roles in two containers, token used once, portal tab closed, AWS mode off leaves it alone) and PortalSignInTest.ParsesPortalLinks; the title label is checked in the same browser test.
