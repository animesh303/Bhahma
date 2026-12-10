# ADR 0001: A patch-based Chromium fork

- Status: Accepted (2026-12-10)
- Relates to: BUILD-R3, BUILD-R4, constraint C2

## Context
We need full Chrome Web Store extension and theme compatibility and the lowest possible overhead. That rules out Electron and CEF shells, whose extension support is partial. A Chromium fork can drift badly from upstream if changes are made all over the tree. That is the main long-term cost for every fork.

## Decision
- Keep all Bhahma code in `src/bhahma`, mirrored into the tree as `//bhahma` (robocopy `/MIR` before each build; siso cannot follow directory junctions, see the BUILD design).
- Upstream changes are small hook patches in `patches/`, applied in order. Each one calls into `//bhahma` and carries a header naming its requirement IDs.
- Pin a single Chromium Stable tag (`chromium_version.txt`).

## Consequences
- Rebasing means re-applying a few dozen small patches. Most conflicts are trivial.
- Some features (vertical rail, frame tint) still need hooks inside `BrowserView` and the frame code, which change often upstream. We accept this, and prefer upstream equivalents where they exist (NAV-T1).
- Builds are slow on the 16 GB machine (C1). Correctness checks lean on unit tests of pure components in `//bhahma/components`, which build quickly.

## Alternatives considered
- **Electron or CEF shell:** fast to build, but extension compatibility is partial. Rejected because of the compatibility requirement.
- **Rebasing on an existing fork (ungoogled-chromium, Thorium):** gives de-Googling for free, but adds a second upstream to track. Rejected for v1. Ungoogled's patch list is used as a reference for LEAN-T1.
