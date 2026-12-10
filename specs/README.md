# Specs: how this project is run

The specs in this folder are the source of truth for Bhahma Browser. Code exists to satisfy them.

## Structure

```
specs/
  00-product/vision.md        why, for whom, success metrics
  00-product/constraints.md   hard limits every spec must respect
  NN-<feature>/requirements.md   WHAT: EARS requirements with stable IDs and acceptance criteria
  NN-<feature>/design.md         HOW: architecture, hook patches, data flow, risks
  NN-<feature>/tasks.md          WORK: tasks with IDs, linked requirement IDs, and the check that proves them
  TRACKING.md                 the single status board (the only place status lives)
  CHANGELOG.md                dated log of spec changes
```

## Feature specs and ID prefixes

| # | Spec | Prefix | Milestone |
|---|---|---|---|
| 01 | [Build system](01-build-system/requirements.md) | `BUILD` | M0 |
| 02 | [Lean defaults](02-lean-defaults/requirements.md) | `LEAN` | M1 |
| 03 | [Navigation UI](03-navigation-ui/requirements.md) | `NAV` | M2 |
| 04 | [Chrome compatibility](04-chrome-compat/requirements.md) | `COMPAT` | M1, M6 |
| 05 | [AWS containers](05-aws-containers/requirements.md) | `CONT` | M1 spike, M4 |
| 06 | [AWS palette and omnibox](06-aws-palette-omnibox/requirements.md) | `PAL` | M3 |
| 07 | [AWS side panel](07-aws-side-panel/requirements.md) | `PANEL` | M5 |
| 08 | [AWS guardrails](08-aws-guardrails/requirements.md) | `GUARD` | M4 |
| 09 | [Packaging and release](09-packaging-release/requirements.md) | `PKG` | M6 |

## Conventions

**Requirement IDs** look like `<PREFIX>-R<n>`, for example `LEAN-R3`. They are never renumbered or reused. A dropped requirement is marked `~~Withdrawn~~` with a reason.

**EARS wording.** Pick the pattern that fits:
- Ubiquitous: "The browser SHALL ..."
- Event: "WHEN <trigger> THEN the browser SHALL ..."
- State: "WHILE <state> the browser SHALL ..."
- Optional: "WHERE <feature is enabled> the browser SHALL ..."
- Unwanted: "IF <condition> THEN the browser SHALL ..."

Every requirement has at least one acceptance criterion (`AC`) that a test or a manual check can prove.

**Task IDs** look like `<PREFIX>-T<n>`. Each task in `tasks.md` lists:
- `Satisfies:` the requirement IDs it covers
- `Proof:` the test name or manual check that verifies it

## Status values (in TRACKING.md only)

| Status | Meaning |
|---|---|
| `todo` | Not started. |
| `in-progress` | Someone (or Claude) is working on it. |
| `blocked` | Cannot proceed. The Notes column says why. |
| `done` | Implemented, but the proof has not been recorded yet. |
| `verified` | The proof ran and passed. The Evidence column holds the test name, command output summary or manual-check note with date. |

## Workflow

1. **Spec.** Write or update the requirements, then the design, then the tasks. Add the task rows to `TRACKING.md`.
2. **Review.** The requirements are read by the owner before implementation starts on a new spec.
3. **Implement.** Set the task to `in-progress`. Code comments reference the task or requirement ID where it helps a reader.
4. **Test.** Run the task's proof.
5. **Record.** Update `TRACKING.md` (status and evidence) in the same commit as the code. Commit messages start with the task ID, for example `LEAN-T2: inject feature overrides`.
6. **Scope change?** Update the requirements first, then log it in `CHANGELOG.md`.

## Definition of done (for a task to be `verified`)

- Its proof passes on the pinned Chromium version.
- `tools/check_specs.ps1` passes.
- Any new user-facing toggle appears in `bhahma://performance` or `bhahma://settings/aws`.
- No new upstream patch is added unless the design names the hook point.
