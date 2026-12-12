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

### PKG-R7 GitHub releases
Each release SHALL be published as a GitHub release of `animesh303/Bhahma`, tagged `v<version>`, with four assets: `BhahmaSetup-<version>.exe`, `Bhahma-<version>-portable.zip` (release config), `SHA256SUMS.txt` and `update.json`, and `docs/releases/<version>.md` as its text. Releases are built and published from the release machine with `tools/release.ps1`. It SHALL refuse to publish unless the release gates pass: clean `main` in sync with `origin`, check_specs with every TRACKING row verified, the batch regression, the release build and packages (portable `-Verify` included), `docs/benchmarks/<version>.md` and `docs/releases/<version>.md`.
- AC1: A dry run writes the four assets and the release text to `out/release/<version>/` and publishes nothing. With a failed gate it stops before building.
- AC2: `-Publish` creates the tag and the release, and `releases/latest/download/update.json` then returns this version.

### PKG-R8 Checksums
Each release SHALL include `SHA256SUMS.txt` with the SHA-256 of the installer and the portable zip, in `sha256sum` format, and the README SHALL say how to check it on Windows.
- AC1: Every line matches `Get-FileHash` of the published file.

### PKG-R9 Installer upgrades within one Chromium tag
WHEN a newer Bhahma release is installed over an older one on the same Chromium tag THEN the installer SHALL upgrade the files, not "repair" the old version. The build writes chrome/VERSION's PATCH as `<chromium patch>*100 + BHAHMA_BUILD*10 + BHAHMA_PATCH`, so BHAHMA_BUILD and BHAHMA_PATCH stay within 0-9 per Chromium major. `bhahma://about` still shows the Chromium tag.
- AC1: Installing 160.0.1.1 over 160.0.1.0 replaces `chrome.dll` and the version folder, keeps User Data and leaves one Apps entry.
- AC2: `BhahmaVersionTest.InstallerVersionCarriesRelease` passes, and the about page shows Chromium 160.0.8195.19.

### PKG-R10 Hosted checks
GitHub-hosted CI SHALL run the checks that need no Chromium checkout on every push and pull request: check_specs, the patch series headers, PowerShell and Python syntax, and on a `v*` tag the release and benchmark documents. Builds never run on GitHub (they need about 100 GB and hours, ADR 0004), and no self-hosted runner is registered.
- AC1: The workflow passes on `main` and fails when a TRACKING row is broken.

### PKG-R11 Public repository
Before the repository is public it SHALL have a LICENSE (BSD-3-Clause, "The Bhahma Authors"), a SECURITY.md with private vulnerability reporting, install and checksum instructions in the README, and no personal email address in commit metadata (GitHub noreply address instead).
- AC1: `git log --all --format='%ae %ce'` lists only noreply addresses, and the tree of `main` is unchanged by the rewrite.
