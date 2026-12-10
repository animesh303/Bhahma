# 08 AWS guardrails: tasks

### GUARD-T1 Write the env classifier, rules pref and unit tests
- Satisfies: GUARD-R1
- Proof: `bhahma_unittests --gtest_filter=EnvClassifier*`.

### GUARD-T2 Add the env colour IDs, frame tint hook and contrast check
- Satisfies: GUARD-R2
- Proof: The `EnvFrameTint*` browser test, plus a manual check with two CWS themes.

### GUARD-T3 Write guardrails.js (destructive dialog intercept) and the fixture test
- Satisfies: GUARD-R3
- Proof: The `ConsoleGuardrails*` browser test on a fixture page.

### GUARD-T4 Write cli_mutation and add the confirmation flow in the panel
- Satisfies: GUARD-R4
- Proof: `CliMutation*` unit tests and the `AwsPanelProdConfirm*` browser test.

### GUARD-T5 Add the account mismatch detection and infobar
- Satisfies: GUARD-R5
- Proof: The `AccountMismatch*` browser test on a fixture page.
