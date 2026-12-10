# 09 Packaging and release: design

Requirements: PKG-R1 to PKG-R6.

- **Installer:** the upstream `//chrome/installer/mini_installer` target, built with branded `install_static` constants (COMPAT-T1). `tools/package.ps1` builds `mini_installer` in the release config, renames it, and computes SHA-256.
- **Portable:** `tools/package.ps1 -Portable` zips the release `chrome.exe`, the versioned dir and a `bhahma.cmd` launcher that passes `--user-data-dir=%~dp0UserData`.
- **Version:** `chrome/VERSION` stays as upstream. A `src/bhahma/VERSION` file holds `BHAHMA_BUILD` and `BHAHMA_PATCH`. The about-page WebUI shows both. The `0070-version-bhahma.patch` hook swaps BUILD and PATCH in the version resource.
- **Update check:** `bhahma::UpdateNotifier` is a KeyedService on local state. It makes a daily `SimpleURLLoader` GET to a configurable URL (pref `bhahma.update.manifest_url`, empty in dev builds, which means disabled). It compares versions and adds an app-menu item through `0071-app-menu-update-item.patch`.
- **Benchmarks:** the scripts come from LEAN-T8. `tools/bench_startup.ps1` measures from process start to the first `navigationStart` of the NTP, using a `--enable-logging` timestamp, taking the median of 10 cold runs after flushing the standby list (needs admin, optional).
- **Signing:** out of scope for v1. Unsigned builds trigger SmartScreen. Documented in the release notes.
