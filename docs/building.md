# Building Bhahma on Windows

Full design: [specs/01-build-system/design.md](../specs/01-build-system/design.md).

## Steps
```powershell
tools\bootstrap.ps1            # prerequisites; re-run until "all prerequisites present"
tools\sync.ps1 -SkipPatches    # Chromium at the pinned tag + dependencies (hours, about 100 GB)
tools\build.ps1                # dev build of chrome (8-15 h first time on 16 GB)
```
Run `sync.ps1` as a **detached process** so it survives a closed terminal or editor session:
```powershell
Start-Process powershell -ArgumentList '-NoProfile','-ExecutionPolicy','Bypass','-File','tools\sync.ps1','-SkipPatches' `
  -RedirectStandardOutput sync.log -RedirectStandardError sync.err.log -WindowStyle Hidden
```

## Machine prerequisites that need you (admin)
| Item | Why | How |
|---|---|---|
| Visual Studio C++ tools, and the Windows SDK version the pinned Chromium requires (10.0.28000 for 160.0.8195.19; `bootstrap.ps1` reads it from `build/vs_toolchain.py`) | Compiler, linker, SDK | The command `bootstrap.ps1` prints |
| SDK "Debugging Tools for Windows" | Required by the build | Settings > Apps > Windows Software Development Kit > Modify |
| Pagefile of at least 32 GB | 16 GB RAM is not enough to link | `sysdm.cpl` > Advanced > Performance > Virtual memory |
| Antivirus exclusion for `chromium\` and `depot_tools\` | Builds are 2–3× slower without it, and git can fail with "Permission denied" | Defender: `Add-MpPreference -ExclusionPath "D:\Bhahma\chromium"`. If another antivirus (e.g. Norton) is active, Defender is off and you must add the exclusion in that product instead. |
| **Smart App Control off** | SAC blocks the unsigned binaries depot_tools downloads (`vpython3.exe`, gn, ninja, clang). Chromium cannot sync or build while it is enforced. | Windows Security > App & browser control > Smart App Control settings > Off |

### About Smart App Control
- It is a real security layer: it blocks unknown, unsigned executables on the whole machine.
- Turning it off is your decision. On many Windows 11 builds it can't be turned back on without resetting or reinstalling Windows, so check what your build's Windows Security page says before switching it off.
- There is no supported per-folder exclusion.
- The alternative is building on another Windows machine or a CI runner without SAC.

## Troubleshooting
| Symptom | Cause | Fix |
|---|---|---|
| `X was blocked by your organization's Device Guard policy`, or CodeIntegrity event 3077 with policy `{0283ac0f-...}` | Smart App Control | See above |
| `sync.ps1`: "chromium/src has local changes" right after an interrupted first sync, with hundreds of thousands of `D` entries in `git status` | The checkout was killed mid-write, so the index is empty or partial | Make sure no `git` process is running, delete `.git\index.lock` and `.git\shallow.lock`, run `git reset -q`, then `git checkout -f tags/<pin>`. Only do this if you have no local patches applied. |
| `A parameter cannot be found that matches parameter name 'Encoding'` | In this environment, `Set-Content -Encoding` fails to bind under Windows PowerShell 5.1 | Scripts use `[IO.File]::WriteAllText` |
| Script dies on a harmless git message | PS 5.1 with `ErrorActionPreference=Stop` turns redirected native stderr (`2>$null`) into an error | Don't redirect native stderr in scripts. Use commands that are silent on the "empty" case. |
| uv/vpython: `invalid peer certificate: UnknownIssuer` | Antivirus HTTPS scanning (here: Norton Web/Mail Shield) re-signs TLS with a root only in the Windows store; uv uses its own bundled roots | `tools/env.ps1` sets `UV_NATIVE_TLS=1` so uv uses the Windows store |
| gclient/gsutil: `CERTIFICATE_VERIFY_FAILED ... unable to get local issuer certificate` | Same antivirus HTTPS scanning; gsutil and Python use bundled CA lists | `tools/env.ps1` builds `out/certs/ca-bundle.pem` (Windows trusted roots + gsutil's list) and sets `BOTO_CONFIG`, `SSL_CERT_FILE`, `REQUESTS_CA_BUNDLE` for build processes only |
| git: `could not write config file .git/config: Permission denied` during sync | A third-party antivirus (here Norton, real-time on; Defender is off, so Defender exclusions do nothing) locks freshly written files | Exclude `D:\Bhahma\chromium` and `D:\Bhahma\depot_tools` in that antivirus. `sync.ps1` retries gclient up to 3 times. |
| siso: `store resolve next dir bhahma failed` | siso cannot follow a directory junction at `chromium\src\bhahma` (older layout) | `build.ps1` now mirrors `src\bhahma` there instead; it removes an old junction automatically. Always edit `D:\Bhahma\src\bhahma`. |
| Build: `... missing and no known rule to make it` for a third_party source file | A dependency fetch kept failing during sync; gclient left an empty repo (no commits) and still reported success | `sync.ps1` now fails and lists such repos. Delete each listed folder and re-run `tools\sync.ps1`. |
| Build: `PermissionError: [WinError 32] ... being used by another process` on a file in `out\dev` | Real-time antivirus (Norton Auto-Protect) briefly holds a freshly written output | `build.ps1` retries (up to 20 attempts, resuming) only when the failure log shows a file-lock error. Also keep the editor out of `chromium\` (`.vscode/settings.json`, `.cursorignore`). |
| Browser tests: `Unexpected termination of a renderer process; status: 3, exit_code: 0xc0000142` | Sandboxed renderers launched by the test binary (`bhahma_browsertests.exe`) fail DLL initialisation on this machine. `chrome.exe` renderers from the same folder start fine with the sandbox on. Suspected cause: Norton DLL injection into restricted-token processes; not yet confirmed. | Run browser tests with `--no-sandbox`, for example `bhahma_browsertests.exe --gtest_filter=Lean* --no-sandbox`. The Lean tests check prefs and features, not the sandbox. |
