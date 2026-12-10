# 01 Build system: requirements

Prefix `BUILD`. Milestone M0. Constraints: C1, C2.

### BUILD-R1 Reproducible toolchain bootstrap
WHEN a developer runs `tools/bootstrap.ps1` on a clean Windows 11 machine THEN it SHALL check for, or install, every prerequisite and report each missing item with the exact fix.
- The prerequisites are Git, Python 3, depot_tools, and VS 2022 with the Desktop C++ workload and the Windows SDK version the pinned Chromium requires (`SDK_VERSION` in `build/vs_toolchain.py`; 10.0.28000 for 160.0.8195.19) including Debugging Tools.
- AC1: Running it twice is idempotent. The second run makes no changes and exits 0.
- AC2: A missing VS install exits non-zero, with a message that gives the exact `winget`/VS Installer command.

### BUILD-R2 Pinned Chromium checkout
The build SHALL use exactly the Chromium tag recorded in `chromium_version.txt`.
- AC1: `tools/sync.ps1` checks out that tag and runs `gclient sync -D`.
- AC2: `chromium/src` `git describe --tags` equals the pinned tag.

### BUILD-R3 Out-of-tree source mount
The `src/bhahma` folder SHALL be visible inside the Chromium tree as `//bhahma`, and `src/bhahma` SHALL stay the only place Bhahma code is edited.
- AC1: `chromium/src/bhahma` is an up-to-date mirror of `src/bhahma`, refreshed by `tools/build.ps1` before every build (robocopy `/MIR`, timestamps kept so builds stay incremental). It is excluded from `chromium/src`'s git status.
- AC2: `gn gen` resolves `//bhahma:*` targets.

### BUILD-R4 Hook patches
Upstream modifications SHALL be stored as ordered patch files in `patches/` and applied by `tools/apply_patches.py`.
- AC1: Applying them to a clean pinned checkout succeeds with no fuzz.
- AC2: `tools/update_patches.py` regenerates `patches/` from the working tree's diff, with byte-identical output if nothing changed.
- AC3: Every patch file has a header comment naming the requirement or task IDs it serves.

### BUILD-R5 One-command builds
WHEN a developer runs `tools/build.ps1 -Config dev|release [-Target <t>]` THEN it SHALL generate `out/<Config>` from `tools/args/<config>.gn` and build the target (default `chrome`).
- AC1: The dev args include `is_debug=false`, `is_component_build=true`, `symbol_level=0` and `chrome_pgo_phase=0`. (`enable_nacl` was dropped: Chromium 160 no longer declares it.)
- AC2: Release args add `is_component_build=false` and are valid on a 16 GB machine (no official build or LTO).
- AC3: Build concurrency defaults to a value that does not exhaust 16 GB RAM, and can be overridden with `-Jobs`.

### BUILD-R6 Vanilla build runs
WHEN M0 completes THEN an unbranded build of the pinned tag SHALL launch and render a web page.
- AC1: `out/dev/chrome.exe --user-data-dir=<tmp> https://example.com` shows the page.

### BUILD-R7 Test targets
The build SHALL define `bhahma_unittests` and `bhahma_browsertests` targets under `//bhahma/test`.
- AC1: Both build and run, and report 0 failures, even when they contain only a smoke test.

### BUILD-R8 Spec traceability check
`tools/check_specs.ps1` SHALL check that:
- every requirement ID is referenced by at least one task row in `TRACKING.md`
- every task row in `TRACKING.md` exists in a `tasks.md`
- every status is valid
- every `verified` row has evidence

- AC1: It exits non-zero and lists the offending IDs when any check fails.
