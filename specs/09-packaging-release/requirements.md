# 09 Packaging and release: requirements

Prefix `PKG`. Milestone M6.

### PKG-R1 Windows installer
The build SHALL produce a per-user Windows installer (`mini_installer.exe`, renamed `BhahmaSetup.exe`). It installs to `%LOCALAPPDATA%\Bhahma\Application`, creates Start-menu and desktop shortcuts, and registers the uninstaller.
- AC1: Install, launch, uninstall. No files are left in `Application`, and user data is kept unless the user chooses to remove it.

### PKG-R2 Portable build
The build SHALL also produce a portable zip that runs with `--user-data-dir` next to the exe.
- AC1: Unzipping and running it writes nothing to `%LOCALAPPDATA%`.

### PKG-R3 Version scheme
The version SHALL be `<chromium-major>.<chromium-minor>.<bhahma-build>.<patch>`, shown in `bhahma://about` together with the Chromium tag.
- AC1: The about page shows both versions.

### PKG-R4 Benchmarks before release
Before any release, `tools/bench_memory.ps1` and `tools/bench_startup.ps1` SHALL be run against stock Chromium at the same tag, with the results in `docs/benchmarks/<version>.md`.
- AC1: LEAN-R10 is met, and cold start is no slower than stock Chromium.

### PKG-R5 Update notification
WHEN a newer release is published THEN the browser SHALL show a non-intrusive "Update available" item in the app menu. It checks a static JSON manifest once a day, and the check can be turned off. v1 has no silent auto-update.
- AC1: A check with a mocked manifest shows the menu item. With checks turned off, it makes no request.

### PKG-R6 Release documentation
Each release SHALL include release notes with the requirement IDs delivered, the Chromium tag, and any known issues.
- AC1: `docs/releases/<version>.md` exists and references TRACKING rows.
