# 01 Build system: tasks

Status is tracked in [../TRACKING.md](../TRACKING.md).

### BUILD-T1 Initialise the repo and spec set
Run `git init`, add `.gitignore` and README, and create the `specs/` skeleton.
- Satisfies: BUILD-R8 (structure)
- Proof: `git log` shows the initial commit, and `check_specs.ps1` runs.

### BUILD-T2 Write tools/check_specs.ps1
- Satisfies: BUILD-R8
- Proof: Exits 0 on the current specs. Exits non-zero when a requirement is removed from TRACKING (manual negative test).

### BUILD-T3 Write tools/bootstrap.ps1
- Satisfies: BUILD-R1
- Proof: Run twice. The second run reports "all prerequisites present" and exits 0.

### BUILD-T4 Install VS 2022 and the Windows SDK (user, admin)
- Satisfies: BUILD-R1
- Proof: `vswhere -requires Microsoft.VisualStudio.Workload.NativeDesktop` returns a path, and the SDK `Debuggers\x64\cdb.exe` exists.

### BUILD-T5 Configure the pagefile and Defender exclusion (user, admin)
- Satisfies: BUILD-R5
- Proof: bootstrap.ps1 reports no warnings.

### BUILD-T6 Pin Chromium and write tools/sync.ps1
Record the current Stable tag in `chromium_version.txt`.
- Satisfies: BUILD-R2, BUILD-R3
- Proof: `git -C chromium/src describe --tags` equals the pin, and `chromium/src/bhahma` mirrors `src/bhahma`.

### BUILD-T7 Write apply_patches.py, update_patches.py and patches/series.txt
- Satisfies: BUILD-R4
- Proof: On a clean checkout, apply, then update, then `git diff --stat patches/` is empty.

### BUILD-T8 Write tools/build.ps1 and the args files
- Satisfies: BUILD-R5
- Proof: `build.ps1 -Config dev` runs `gn gen` successfully.

### BUILD-T9 First vanilla build
- Satisfies: BUILD-R6
- Proof: chrome.exe opens example.com. Record the build duration in the Evidence column.

### BUILD-T10 Add the //bhahma skeleton and test targets
Add the `src/bhahma/BUILD.gn` group, the `bhahma_unittests` and `bhahma_browsertests` smoke tests, and the hook patch `0001-build-add-bhahma-deps.patch`.
- Satisfies: BUILD-R3, BUILD-R7
- Proof: Both test binaries run with 0 failures.
