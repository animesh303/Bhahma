# Bhahma Browser

A lean, keyboard-first Chromium fork that keeps full Chrome Web Store extension and theme compatibility. It ships with opt-in native tools for engineers who work in AWS.

- **Lean by default:** heavy features are off until you turn them on in `bhahma://performance`.
- **Fast navigation:** a vertical tab rail, a compact single-row toolbar, a Ctrl+K command palette and split view.
- **Chrome-compatible:** the extension and theme systems are unmodified upstream Chromium.
- **AWS mode (opt-in):** multi-account containers, ARN-aware omnibox and palette, side-panel tools (log tail, CLI runner, cost glance) and prod guardrails.

## Install

Bhahma runs on Windows 10 and 11 (x64). Download from the [latest release](https://github.com/animesh303/Bhahma/releases/latest):

- **Installer:** `BhahmaSetup-<version>.exe` installs for the current user (no admin rights) with Start-menu and desktop shortcuts. Uninstall from Settings > Apps; your profile in `%LOCALAPPDATA%\Bhahma\User Data` is kept.
- **Portable:** unzip `Bhahma-<version>-portable.zip` anywhere and run `bhahma.cmd`. The profile stays in the `UserData` folder next to it; delete the folder to remove Bhahma.

Releases are not code-signed yet, so Windows SmartScreen warns on first run: check the file as below, then choose **More info** and **Run anyway**.

Bhahma checks once a day whether a newer release exists and then shows **Update available** in the app menu. It never downloads or installs anything by itself. Turn the check off in `bhahma://performance`; `bhahma://about` shows its state.

### Verify the download

Each release has `SHA256SUMS.txt`. Compare it with the hash of the file you downloaded:

```powershell
Get-FileHash .\BhahmaSetup-160.0.1.0.exe -Algorithm SHA256   # PowerShell
```
```sh
sha256sum -c SHA256SUMS.txt --ignore-missing                   # Git Bash, WSL, Linux
```

## Build from source

You need Windows 10 or 11, 16 GB of RAM or more, about 100 GB of free disk and Visual Studio's C++ tools. The first build takes many hours. Steps: [docs/building.md](docs/building.md). How releases are made: [docs/releasing.md](docs/releasing.md).

## Repository layout

| Path | Purpose |
|---|---|
| `specs/` | **Source of truth.** Product vision, per-feature requirements, design and tasks, plus `TRACKING.md`. |
| `docs/adr/` | Architecture decision records. |
| `src/bhahma/` | All Bhahma code, mounted into the Chromium tree as `//bhahma`. |
| `patches/` | Minimal hook patches applied to upstream Chromium. |
| `tools/` | Bootstrap, sync, patch, build and spec-check scripts. |
| `chromium/`, `depot_tools/` | Upstream checkout (gitignored, about 100 GB). |

## Working method

This project is spec-driven. Read [specs/README.md](specs/README.md) before changing anything. Every code change traces back to a requirement ID, and [specs/TRACKING.md](specs/TRACKING.md) is the single status board.

```powershell
powershell -ExecutionPolicy Bypass -File tools\check_specs.ps1   # traceability check
```

Build instructions: [specs/01-build-system/design.md](specs/01-build-system/design.md).

## License

Bhahma's own code is under the [BSD-3-Clause license](LICENSE). It is built on [Chromium](https://www.chromium.org), whose code keeps its own licenses: the patches in `patches/` modify Chromium files and are offered under Chromium's license, and binary releases list Chromium's third-party credits at `chrome://credits`. Security reports: [SECURITY.md](SECURITY.md).
