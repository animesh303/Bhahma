# 09 Packaging and release: tasks

### PKG-T1 Write the version file, the about page and the version patch
- Satisfies: PKG-R3
- Proof: A manual check of `bhahma://about`.

### PKG-T2 Write package.ps1 for the installer and run an install/uninstall check
- Satisfies: PKG-R1
- Proof: A manual checklist with the date.

### PKG-T3 Build the portable zip
- Satisfies: PKG-R2
- Proof: A manual check that nothing is written to `%LOCALAPPDATA%` (Procmon or a dir diff).

### PKG-T4 Write bench_startup.ps1 and run the release benchmarks
- Satisfies: PKG-R4
- Proof: `docs/benchmarks/<version>.md`.

### PKG-T5 Build the update notifier
- Satisfies: PKG-R5
- Proof: The `UpdateNotifier*` browser test with a mock server.

### PKG-T6 Write the release notes template and the first release notes
- Satisfies: PKG-R6
- Proof: `docs/releases/<version>.md`.
