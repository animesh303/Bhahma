# Spec changelog

Newest first. Every scope or requirement change gets an entry with the affected IDs.

## 2026-12-10 (evening)
- BUILD-R3: `//bhahma` is now a robocopy mirror of `src/bhahma` refreshed before each build, not a directory junction. siso cannot resolve paths through junctions, and symlinks need admin or Developer Mode. ADR 0001 updated.
- BUILD-R5 AC1: `enable_nacl=false` removed from the build args; Chromium 160 no longer declares that argument (gn warned it was unused).
- BUILD-R1: the Windows SDK requirement now follows the pinned Chromium (`SDK_VERSION` in `build/vs_toolchain.py`) instead of a fixed 10.0.26100. Chromium 160 needs 10.0.28000. bootstrap.ps1 checks it once the checkout exists.

## 2026-12-10 (later)
- Constraint C1 (build machine): Smart App Control must be off to sync or build (it blocks depot_tools binaries). bootstrap.ps1 now checks it. BUILD-T6 is blocked on this decision.
- docs/building.md added (prerequisites and troubleshooting).

## 2026-12-10
- Initial spec set created from the approved plan: vision, constraints, and feature specs 01–09 (BUILD, LEAN, NAV, COMPAT, CONT, PAL, PANEL, GUARD, PKG).
- ADRs 0001–0003 accepted.
