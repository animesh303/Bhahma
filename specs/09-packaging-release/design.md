# 09 Packaging and release: design

Requirements: PKG-R1 to PKG-R6.

- **Installer:** the upstream `//chrome/installer/mini_installer` target, built with branded `install_static` constants (COMPAT-T1). `tools/package.ps1` builds `mini_installer` in the release config, renames it, and computes SHA-256.
- **Portable:** `tools/package.ps1 -Portable` zips the release `chrome.exe`, the versioned dir and a `bhahma.cmd` launcher that passes `--user-data-dir=%~dp0UserData`.
- **Version:** `chrome/VERSION` stays as upstream (superseded 2026-12-12 by PKG-R9, see "Releases on GitHub"). A `src/bhahma/VERSION` file holds `BHAHMA_BUILD` and `BHAHMA_PATCH`. The about-page WebUI shows both. The `0070-version-bhahma.patch` hook swaps BUILD and PATCH in the version resource.
- **Update check:** `bhahma::UpdateNotifier` is a KeyedService on local state. It makes a daily `SimpleURLLoader` GET to a configurable URL (pref `bhahma.update.manifest_url`, empty in dev builds, which means disabled). It compares versions and adds an app-menu item through `0071-app-menu-update-item.patch`.
- **Benchmarks:** the scripts come from LEAN-T8. `tools/bench_startup.ps1` measures from process start to the first `navigationStart` of the NTP, using a `--enable-logging` timestamp, taking the median of 10 cold runs after flushing the standby list (needs admin, optional).
- **Signing:** out of scope for v1. Unsigned builds trigger SmartScreen. Documented in the release notes.

## As built (2026-12-12)
- **Version (PKG-T1):** `//bhahma/components/version` runs `process_version` on `//chrome/VERSION` and `//bhahma/VERSION`. `BhahmaVersion()` returns `160.0.1.0`, `ChromiumVersion()` returns `160.0.8195.19`, and `CompareVersions()` backs the update check. The version resource still carries Chromium's version, so the user agent and extension checks are unchanged; there is no `0070` patch. `bhahma://about` (`chrome://bhahma-about`, registered by 0008) is a static page filled by WebUI strings, with the update state on `body[data-update]` (`off`, `unconfigured`, `current`, `available`).
- **Update check (PKG-T5):** `bhahma::update::UpdateNotifier` is one object per process, not a KeyedService. `CreateUpdateAction` in browser_actions.cc (0012) creates it with the first window. The local-state prefs come from `//bhahma/browser/update:prefs`, registered by lean_prefs. The manifest URL default is the GN arg `bhahma_update_manifest_url` (empty in dev, so nothing is ever fetched). The first check runs at least 5 minutes after start, then every 24 h from `bhahma.update.last_check`. The GET sends no cookies, bypasses the cache and reads at most 16 KB. The manifest's `url` must be https (http only to loopback, for tests). The switch is the lean catalog item `update_check`; turning it off cancels a request in flight and hides an earlier result. The menu item comes from `0024-app-menu-bhahma-update-item.patch` (not 0071), and command `IDC_BHAHMA_UPDATE_AVAILABLE` (39092) opens the release page in a new tab.
- **Portable (PKG-T3):** `tools/package.ps1 -Portable` flattens the `[GENERAL]`, `[HIDPI]` and `[FFMPEG]` files of `chrome.release` into `App\` (in a component build, every DLL too), next to `bhahma.cmd` and a README. `bhahma.cmd` also points `TEMP`/`TMP` into `UserData\Temp`. On first run it grants ALL APPLICATION PACKAGES and ALL RESTRICTED APPLICATION PACKAGES (S-1-15-2-1, S-1-15-2-2) read and execute on `App\`, marked by `App\.sandbox-acl`. Without that, a zip unzipped where those groups have no access (found on D:) crashes at start: "Sandbox cannot access executable". `-Verify` fails if the browser is no longer running at the end, so a crash can't pass as "nothing written". `-Verify` unzips the package, runs it, stops only the processes started from the unzipped copy, and fails if anything browser-like was written under `%LOCALAPPDATA%`.
- **Installer (PKG-T2):** `tools/package.ps1 -Config release -Installer` builds `mini_installer` and copies it to `out\package\release\BhahmaSetup-<version>.exe` (release packages go to `out\package\release`, since 2026-12-12). It refuses to run without an existing release output dir, because the first release build takes hours.

## Releases on GitHub (M7, 2026-12-12)
- **Runbook:** `docs/releasing.md`. **Decision:** ADR 0004 (releases built locally).
- **Installer version (PKG-T9):**
  - `tools/env.ps1` `Set-BhahmaChromeVersion` runs in every `build.ps1`. It writes chrome/VERSION `PATCH = <chromium patch>*100 + BHAHMA_BUILD*10 + BHAHMA_PATCH` from `chromium_version.txt` and `src/bhahma/VERSION`, and rewrites the file only when the value changes. Bhahma 160.0.1.0 on 160.0.8195.19 is installer version 160.0.8195.1910.
  - Each field of a Windows file version is 16 bits, so the Chromium patch is multiplied by 100 and BHAHMA_BUILD and BHAHMA_PATCH stay within 0 to 9 per Chromium major.
  - `ChromiumVersion()` divides by 100, so `bhahma://about` still shows the tag.
  - The user agent carries only the major version. Client hints and `navigator.userAgentData` full versions show the encoded patch.
  - This is not a hook patch: `sync.ps1` restores the file, and the next build writes it again.
- **Packages (PKG-T8):** `package.ps1` writes `SHA256SUMS.txt` and `update.json` (`{"version", "url"}`, the format `ParseManifest` reads; `url` is the release page) next to the packages.
- **Update URL:** `tools/args/release.gn` sets `bhahma_update_manifest_url` to `https://github.com/animesh303/Bhahma/releases/latest/download/update.json`. GitHub redirects that URL to the newest stable release's asset, and `SimpleURLLoader` follows the redirect (UpdateNotifierBrowserTest.FollowsRedirect).
- **Release script (PKG-T7):** `tools/release.ps1 -Version <v>` runs the gates (PKG-R7), then the release build, the installer and the portable zip (`-Verify`), and writes `out/release/<v>/`. `-Publish` tags and runs `gh release create --latest`.
- **Hosted checks (PKG-T10):** `.github/workflows/checks.yml`.

