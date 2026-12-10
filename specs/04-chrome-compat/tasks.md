# 04 Chrome compatibility: tasks

### COMPAT-T1 Add branding resources and the branding patch
- Satisfies: COMPAT-R4
- Proof: A strings grep of the built pak and the data-dir path check.

### COMPAT-T2 Hide sign-in and the API-keys infobar
- Satisfies: COMPAT-R5
- Proof: The `CompatNoSignin*` browser test.

### COMPAT-T3 Manual extension and theme compatibility pass
- Satisfies: COMPAT-R1, COMPAT-R2
- Proof: A checklist with the date: uBO Lite, Bitwarden, React DevTools, two themes.

### COMPAT-T4 Run the upstream extension and theme test subsets
- Satisfies: COMPAT-R3
- Proof: The test command output summary shows 0 failures.

### COMPAT-T5 Build the Chrome profile importer and UI
- Satisfies: COMPAT-R6
- Proof: `ChromeImporter*` unit tests with fixture profile files, plus a manual import from a real Chrome profile.

### COMPAT-T6 Default-browser registration check
- Satisfies: COMPAT-R7
- Proof: Manual check on the installed build (depends on PKG-T2).
