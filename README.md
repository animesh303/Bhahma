# Bhahma Browser

A lean, keyboard-first Chromium fork that keeps full Chrome Web Store extension and theme compatibility. It ships with opt-in native tools for engineers who work in AWS.

- **Lean by default:** heavy features are off until you turn them on in `bhahma://performance`.
- **Fast navigation:** a vertical tab rail, a compact single-row toolbar, a Ctrl+K command palette and split view.
- **Chrome-compatible:** the extension and theme systems are unmodified upstream Chromium.
- **AWS mode (opt-in):** multi-account containers, ARN-aware omnibox and palette, side-panel tools (log tail, CLI runner, cost glance) and prod guardrails.

## Repository layout

| Path | Purpose |
|---|---|
| `specs/` | **Source of truth.** Product vision, per-feature requirements, design and tasks, plus `TRACKING.md`. |
| `docs/adr/` | Architecture decision records. |
| `src/bhahma/` | All Bhahma code, mounted into the Chromium tree as `//bhahma`. |
| `patches/` | Minimal hook patches applied to upstream Chromium. |
| `tools/` | Bootstrap, sync, patch, build and spec-check scripts. |
| `chromium/`, `depot_tools/` | Upstream checkout (gitignored, about 100 GB). |

## Working method

This project is spec-driven. Read [specs/README.md](specs/README.md) before changing anything. Every code change traces back to a requirement ID, and [specs/TRACKING.md](specs/TRACKING.md) is the single status board.

```powershell
powershell -ExecutionPolicy Bypass -File tools\check_specs.ps1   # traceability check
```

Build instructions: [specs/01-build-system/design.md](specs/01-build-system/design.md).
