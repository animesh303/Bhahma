# ADR 0004: Build and publish releases from the release machine, not in CI

- Status: Accepted (2026-12-12)
- Relates to: PKG-R7, PKG-R10

## Context
GitHub-hosted runners can't build Bhahma:
- A Chromium checkout and release build need about 100 GB of disk and several hours.
- Hosted Windows runners have about 14 GB free and a 6-hour job limit.

A self-hosted runner on the release machine could build Bhahma, but the repository is public. Any workflow change that reached that runner could run code on a personal PC that holds AWS credentials.

## Decision
- **Releases are built and published on the release machine with `tools/release.ps1`.** It checks the release gates, builds, packages, writes checksums and `update.json`, and publishes with `gh release create`. The default is a dry run.
- **GitHub Actions runs only `.github/workflows/checks.yml` on hosted runners.** These are checks that need no Chromium checkout: specs, patch headers, script syntax and release documents.
- **No self-hosted runner is registered.**

## Consequences
- **Releases depend on one machine being set up** (BUILD-R1 to R5). `docs/releasing.md` is the runbook.
- **Nothing in GitHub can execute code on the release machine,** and pull requests can't trigger builds.
- **Release builds aren't reproducible in CI.** `SHA256SUMS.txt` lets users check that what they downloaded matches what was published.
- **If a larger build host becomes available, this can be revisited.** For example a dedicated VM with 32 GB or more RAM and 200 GB of disk, used as an ephemeral self-hosted runner that accepts only `workflow_dispatch`.
