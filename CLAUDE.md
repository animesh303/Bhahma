# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## What this is

Bhahma is a Windows-only Chromium fork (pinned stable tag in `chromium_version.txt`). The repo does **not** contain Chromium. It holds only Bhahma's own code, hook patches and specs. The upstream checkout lives in `chromium/` and `depot_tools/` (gitignored, about 100 GB, synced by `tools\sync.ps1`). Don't read or edit inside `chromium/` casually: `.cursorignore` excludes it, and indexing it is very slow.

## Architecture

- `src/bhahma/` is **the only place to edit Bhahma code**. It is mirrored (robocopy `/MIR`) into `chromium/src/bhahma` as `//bhahma` before every build, because siso cannot follow junctions. Edits made in `chromium/src/bhahma` are overwritten.
- `patches/*.patch` are minimal hook patches against upstream Chromium, applied in the order of `patches/series.txt` by `tools/apply_patches.py`. Each calls into `//bhahma`. Every patch starts with a `# Serves: <task/req IDs>` line and a `# Files:` block listing the upstream paths it owns. CI fails if either is missing or a patch is not in `series.txt`. Edit the patched upstream file in `chromium/src`, then regenerate with `tools/update_patches.py`. It is deterministic. Do not hand-edit patch bodies. New patches need a hook point named in the feature's design (ADR 0001).
- Code layout under `src/bhahma/`: `components/` (pure, dependency-free logic: aws config parser, palette, url, version; unit-tested and quick to build), `browser/` (feature code by area: `lean`, `nav`, `aws`, `containers`, `guardrails`, `autocomplete`, `compat`, `extensions`, `importer`, WebUI under `resources/`), `app/` (branding/theme overlay), `test/`.
- Keep logic in `components/` where possible. Browser-process code there needs the full Chromium build to test.
- Containers are isolated through fixed `StoragePartitionConfig`s (`bhahma-ct`), not profiles (ADR 0002). AWS access goes through the AWS CLI v2 via `AwsCliRunner`, never an SDK (ADR 0003). Every Bhahma `KeyedService` factory must be registered in `ChromeBrowserMainExtraPartsProfiles` (patch 0002), or a DCHECK fires. AWS features are gated by the pref `bhahma.aws.enabled` and are off by default, so nothing reads `~/.aws` unless the user opts in.
- Releases are built locally, not in CI (ADR 0004). CI (`.github/workflows/checks.yml`) only runs spec traceability, patch-header checks, and parse/compile checks of `tools/`.

## Spec-driven workflow (read `specs/README.md` before changing anything)

- `specs/NN-<feature>/{requirements,design,tasks}.md` are the source of truth. IDs are `<PREFIX>-R<n>` (requirements) and `<PREFIX>-T<n>` (tasks). IDs are never renumbered or reused.
- `specs/TRACKING.md` is the **only** place status lives (`todo`, `in-progress`, `blocked`, `done`, `verified`). Update it in the same commit as the code. A scope change updates the requirements first, then `specs/CHANGELOG.md`.
- Commit messages start with the task ID, for example `LEAN-T2: inject feature overrides`.
- A task is `verified` only when its proof passes on the pinned Chromium and `check_specs.ps1` passes. Any new user-facing toggle must appear in `bhahma://performance` or `bhahma://settings/aws`.

## Commands (PowerShell, from the repo root)

```powershell
tools\bootstrap.ps1                  # check prerequisites; re-run until "all prerequisites present"
tools\sync.ps1 -SkipPatches          # fetch Chromium at the pin (hours; run detached, see docs/building.md)
python tools\apply_patches.py        # apply patches/series.txt (idempotent)
python tools\update_patches.py       # regenerate patches from the chromium/src working tree
tools\build.ps1                      # dev build of chrome (hours the first time)
tools\build.ps1 -Target bhahma_unittests -Jobs 6
tools\build.ps1 -Config release -Target mini_installer
tools\check_specs.ps1                # spec traceability check (also run in CI)
tools\quickcheck_components.ps1 -Filter 'Aws*'   # MSVC + googletest on //bhahma/components only; minutes, no GN
```

Run tests through the build lock (builds and test runs share `chromium/src` and `out/<config>` and must not overlap; 16 GB RAM):

```powershell
powershell -File tools\locked.ps1 out\dev\bhahma_unittests.exe --gtest_filter=Aws*
powershell -File tools\locked.ps1 out\dev\bhahma_browsertests.exe --gtest_filter=Lean* --no-sandbox
```

- Browser tests need `--no-sandbox` on this machine (renderers fail with `0xc0000142` otherwise).
- Keep `-Jobs` at 6. Higher thrashes memory.
- `tools\quickcheck_components.ps1` is a fast check only. The GN targets `bhahma_unittests` and `bhahma_browsertests` are the authoritative proof.
- Tests must never run the real AWS CLI or touch `~/.aws`. They use the fake `aws.exe` (`//bhahma/browser/aws:fake_aws`).
- Scripts must be Windows PowerShell 5.1 compatible. Don't use `Set-Content -Encoding` (use `[IO.File]::WriteAllText`) and don't redirect native stderr with `2>$null`.

## Testing cadence

Per feature, build and run only that feature's tests (`--gtest_filter`). Run the full regression once per batch of features, or at a milestone end, before committing the batch: `tools\batch_regression.ps1`. It runs both suites, the 10-minute idle network check and `check_specs` under one lock, with logs in `out\regression\<timestamp>\`. If it fails, find which feature caused it before committing. Record TRACKING evidence from the batch run.

## Release

Version is `<chromium major>.<minor>.<BHAHMA_BUILD>.<BHAHMA_PATCH>`, from `chromium_version.txt` and `src/bhahma/VERSION`. Both Bhahma numbers stay in 0 to 9. `build.ps1` writes the installer version into `chrome/VERSION`. The runbook is `docs/releasing.md` and the entry point is `tools\release.ps1` (dry run stages files and publishes nothing). A tagged release needs `docs/releases/<version>.md` and `docs/benchmarks/<version>.md`.

## Machine constraints

Smart App Control must be off, antivirus (Norton here) needs exclusions for `chromium\` and `depot_tools\`, and a 32 GB pagefile is required. TLS-inspecting antivirus breaks uv, gsutil and vpython, and `tools/env.ps1` works around it. Troubleshooting table: `docs/building.md`.
