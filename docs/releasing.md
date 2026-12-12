# Releasing Bhahma

Requirements: PKG-R7 to PKG-R11 in [specs/09-packaging-release](../specs/09-packaging-release/requirements.md). Why releases are built on one machine and not in CI: [ADR 0004](adr/0004-releases-built-locally.md).

## Versions

| | Example | Where it comes from |
|---|---|---|
| Bhahma version and git tag | `160.0.1.0`, tag `v160.0.1.0` | `<chromium major>.<chromium minor>.<BHAHMA_BUILD>.<BHAHMA_PATCH>`, from `chromium_version.txt` and `src/bhahma/VERSION` (PKG-R3) |
| Installer version (Windows Apps list) | `160.0.8195.1910` | `<major>.<minor>.<build>.<chromium patch × 100 + BHAHMA_BUILD × 10 + BHAHMA_PATCH>` (PKG-R9). `build.ps1` writes it to `chrome/VERSION`; it lets one release install over another on the same Chromium tag. |

- **Feature release:** bump `BHAHMA_BUILD`.
- **Fix-only release:** bump `BHAHMA_PATCH`.
- **New Chromium major:** the version resets to `<major>.0.1.0`.
- Both numbers stay in 0 to 9 within one Chromium major. `build.ps1` refuses anything else.

Releases are cut from `main`. A `release/<major>` branch is made only when a fix has to ship for an older Chromium major after `main` has moved on.

## Cadence

1. **Chromium security fixes, weekly.** Check [chromiumdash](https://chromiumdash.appspot.com/releases?platform=Windows) for a new stable point release of the major Bhahma is on. Rebase within 7 days of it appearing and ship a patch release.
2. **New Chromium major, about every 4 weeks.** Rebase (below). Ship once the batch regression and benchmarks pass.
3. **Features:** whenever a milestone is verified.

## Release runbook

1. Make sure every task in `specs/TRACKING.md` is verified, and `main` is pushed.
2. Write `docs/releases/<version>.md`: the Chromium tag, the requirement IDs delivered with their TRACKING rows, and known issues (PKG-R6). It becomes the GitHub release text.
3. Run the benchmarks on a release build and write `docs/benchmarks/<version>.md`:
   - `tools/bench_memory.ps1`: median of 3 rounds, at most 0.70 of stock (LEAN-R10).
   - `tools/bench_startup.ps1`: at parity with stock (PKG-R4).
4. Commit and push the two documents.
5. Dry run:
   ```powershell
   powershell -ExecutionPolicy Bypass -File tools\release.ps1
   ```
   It checks the gates, runs the batch regression, builds the release config, packages the installer and the portable zip, and stages four files in `out\release\<version>\`: `BhahmaSetup-<version>.exe`, `Bhahma-<version>-portable.zip`, `SHA256SUMS.txt` and `update.json`. It publishes nothing. A full run takes hours: the release link is the slow part.
6. Check the staged files. On a clean Windows user, or another PC, install from `BhahmaSetup-<version>.exe`, start Bhahma, open `bhahma://about`, then uninstall.
7. Publish, reusing the packages from step 5:
   ```powershell
   gh auth status                                     # once per machine: gh auth login
   powershell -ExecutionPolicy Bypass -File tools\release.ps1 -Publish -SkipBuild
   ```
   This reruns the gates, tags `v<version>`, pushes the tag, creates the GitHub release with the four files (marked latest) and checks that `releases/latest/download/update.json` returns the new version. `-SkipBuild` reuses `out\package\release` only if it was built from the same commit.
8. Update `specs/TRACKING.md` and `specs/CHANGELOG.md`.

### Update check

Release builds read `https://github.com/animesh303/Bhahma/releases/latest/download/update.json` once a day (`bhahma_update_manifest_url` in `tools/args/release.gn`). GitHub answers with a redirect to the newest release's `update.json`, so the URL never changes. Publishing a release is all it takes for older installs to show **Update available**. Dev builds have no URL and never check.

### A bad release

- Mark a better release as latest (`gh release edit v<good> --latest`), or delete the bad one (`gh release delete v<bad>`). Installs stop being offered it at their next daily check.
- Never reuse a version number. Fix forward with the next `BHAHMA_PATCH`.
- `v*` tags are immutable (repository ruleset "release tags: immutable"): deleting a release keeps its tag, which is what stops the version being reused. `main` cannot be force-pushed or deleted (ruleset "main: no force-push or deletion").

## Rebase runbook (new Chromium tag)

```powershell
powershell -ExecutionPolicy Bypass -File tools\release.ps1 -Rebase 160.0.8195.42
```

In order, it:
1. Regenerates `patches/` from `chromium/src` and stops if that changes anything, so no hook edit is lost.
2. Resets `chromium/src`.
3. Writes the new tag to `chromium_version.txt`.
4. Bumps `src/bhahma/VERSION`: `BHAHMA_PATCH + 1` within a major, `1.0` for a new major.
5. Runs `tools\sync.ps1`, which checks out the tag, syncs dependencies, applies the patches and the branding.
6. Builds dev and runs the batch regression.

It commits and publishes nothing.

If a patch no longer applies, `sync.ps1` names it. To fix it:
1. Make the edit by hand in `chromium/src`.
2. Run `python tools\update_patches.py` from `chromium\src`.
3. Run `tools\sync.ps1` again.

For a new major, also:
- Read the Chromium release notes for removed or renamed APIs the hooks use.
- Rerun the compatibility suite (COMPAT-T4).
- Check the Windows SDK version `bootstrap.ps1` reports.

Then review the diff and commit, and follow the release runbook.

## GitHub checks

`.github/workflows/checks.yml` runs on every push and pull request (PKG-R10):
- `check_specs`;
- the patch headers;
- a parse of every `tools\*.ps1` and a compile of every `tools\*.py`;
- on a `v*` tag, the presence of the release and benchmark documents.

It never builds Chromium. There is no self-hosted runner, so nothing on GitHub can run code on the release machine.
