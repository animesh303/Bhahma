# 07 AWS side panel: tasks

### PANEL-T1 Register the side panel entry and coordinator
- Satisfies: PANEL-R1
- Proof: The `AwsSidePanel*` browser test: the entry exists only in AWS mode, and nothing is created before the panel opens.

### PANEL-T2 Add the panel WebUI shell and Mojo handler
- Satisfies: PANEL-R1
- Proof: Browser test: open and close the panel, with a process-exit assertion using the fake CLI.

### PANEL-T3 Build the CLI tab: tokeniser, run, stream, cancel, output cap
- Satisfies: PANEL-R2
- Proof: `CliTokenizer*` unit tests and the `AwsPanelCli*` browser test with the fake CLI.

### PANEL-T4 Add command history with redaction
- Satisfies: PANEL-R2
- Proof: `CliHistoryRedaction*` unit tests.

### PANEL-T5 Build the Logs tab: group picker, tail stream, ring buffer
- Satisfies: PANEL-R3
- Proof: The `AwsPanelLogs*` browser test with the fake CLI streaming lines, plus a manual check against a real log group.

### PANEL-T6 Build the Cost tab: queries, cache, error mapping
- Satisfies: PANEL-R4
- Proof: The `AwsPanelCost*` browser test with canned CLI JSON, plus a manual check against a real account.

### PANEL-T7 Add CLI detection and the install-instructions state
- Satisfies: PANEL-R5
- Proof: The `AwsPanelNoCli*` browser test.
