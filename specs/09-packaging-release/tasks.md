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

### PKG-T7 Write tools/release.ps1 and publish the first GitHub release
- Satisfies: PKG-R7
- Proof: The dry-run output and the published release page with four assets; `update.json` from `releases/latest/download`.

### PKG-T8 Write SHA256SUMS.txt and update.json in package.ps1
- Satisfies: PKG-R8, PKG-R7
- Proof: `SHA256SUMS.txt` lines equal `Get-FileHash` of the files.

### PKG-T9 Encode the Bhahma release in the installer version and test an upgrade
- Satisfies: PKG-R9
- Proof: The upgrade check (160.0.1.0, then 160.0.1.1 over it) and BhahmaVersionTest.

### PKG-T10 Add the GitHub checks workflow and issue and pull request templates
- Satisfies: PKG-R10
- Proof: The workflow run on `main`, and a failing run on a scratch branch with a broken TRACKING row.

### PKG-T11 Prepare the repository for public release
- Satisfies: PKG-R11
- Proof: LICENSE, SECURITY.md and the README sections exist; the author and committer check; the repository is public.
