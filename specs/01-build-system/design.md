# 01 Build system: design

Requirements: BUILD-R1 to BUILD-R8.

## Layout

```
d:\Bhahma\
  chromium_version.txt     e.g. 14x.0.xxxx.yy  (latest Stable from chromiumdash.appspot.com at bootstrap time)
  depot_tools\             git clone https://chromium.googlesource.com/chromium/tools/depot_tools.git
  chromium\.gclient        solutions: src, custom_vars: checkout_nacl=False, checkout_pgo_profiles=False
  chromium\src\            upstream
  chromium\src\bhahma     mirror of d:\Bhahma\src\bhahma (robocopy /MIR before each build; never edit it)
  out\                     NOT used; build output lives in chromium\src\out\<config> (gn convention)
```

## Environment (set by the tools scripts, never globally)
- `DEPOT_TOOLS_WIN_TOOLCHAIN=0`: use the locally installed VS, not Google's internal toolchain.
- `PATH` is prefixed with `d:\Bhahma\depot_tools`.
- `vs2022_install` points to the VS install path found by `vswhere`.

## Scripts
| Script | Behaviour |
|---|---|
| `tools/bootstrap.ps1` | 1. `vswhere` checks for VS 2022 with `Microsoft.VisualStudio.Workload.NativeDesktop` and the Windows SDK named by `SDK_VERSION` in the pinned `build/vs_toolchain.py` (checked once the checkout exists); it fails with the install command if they are missing. 2. Installs Git and Python through `winget` at user scope if they are missing. 3. Clones depot_tools if missing. 4. Runs `git config --global core.longpaths true` and the related depot_tools git settings. 5. Checks that the D: pagefile is at least 32 GB and warns if not. 6. Checks for a Defender exclusion and prints the admin command if it is missing. |
| `tools/sync.ps1` | First run: `fetch --nohooks --no-history chromium` inside `chromium\`. Every run: `git fetch --depth 1 origin tag <pin>` → `git checkout <pin>` → `gclient sync -D --no-history --jobs 8` (up to 5 attempts; gclient resumes) → mirror `src/bhahma` and add `/bhahma` to `chromium/src/.git/info/exclude` → `apply_patches.py`. Long runs should be launched as a detached process (see docs/building.md). |
| `tools/apply_patches.py` | Applies `patches/*.patch` in lexical order with `git apply --3way`, and stops at the first failure. |
| `tools/update_patches.py` | For each file in `patches/series.txt`, regenerates the diff of the listed upstream paths. |
| `tools/build.ps1` | `gn gen out\<cfg> --args=<contents of tools/args/<cfg>.gn>` then `autoninja -C out\<cfg> <target> -j <Jobs>`. |
| `tools/check_specs.ps1` | Parses `requirements.md`, `tasks.md` and `TRACKING.md` with regexes. See BUILD-R8. |

## Build args
`tools/args/dev.gn`
```
is_debug = false
is_component_build = true
symbol_level = 0
blink_symbol_level = 0
v8_symbol_level = 0
chrome_pgo_phase = 0
treat_warnings_as_errors = false   # only while bringing up; re-enabled at M2
```
`release.gn` = dev with `is_component_build = false`.

## Concurrency (BUILD-R5 AC3)
Each clang-cl job peaks at about 1–1.5 GB, and linking `chrome.dll` takes about 6–10 GB. The default is `-j 10`. Lower it to 6 if the pagefile thrashes. Siso and Reclient remote execution are not available.

## Risks
| Risk | Mitigation |
|---|---|
| OOM while linking | A 32 GB pagefile, the component build for dev, and `-j` lowered for the final link. |
| Defender slows I/O by 2–3× | An exclusion for `d:\Bhahma\chromium` (admin, done by the user). |
| Upstream renames break patches | Hook-only patches (C2). Patch failures are fixed one at a time during a rebase. |
| `fetch` interrupted | `gclient sync` resumes it. Scripts are idempotent. |

## Why a mirror, not a junction (BUILD-R3)
siso, Chromium's build runner, cannot resolve paths through Windows directory junctions (`store resolve next dir bhahma failed`). Directory symlinks would need admin rights or Developer Mode. A `robocopy /MIR` copy needs neither, and because robocopy keeps timestamps and skips unchanged files, incremental builds still rebuild only what changed. The risk is someone editing the mirror; `build.ps1` overwrites it on every run, and docs/building.md says to edit `src/bhahma` only.
