# Constraints

Every spec must respect these. If a constraint has to change, update this file and `CHANGELOG.md` first.

## C1. Build machine
- Windows 11 Pro, 16 GB RAM, 20 logical cores, about 211 GB free on D:.
- 16 GB is the minimum Chromium supports. A pagefile of at least 32 GB on D: is required.
- Local builds use `symbol_level=0`, `blink_symbol_level=0`, `is_official_build=false` and `chrome_pgo_phase=0`. Official, PGO and LTO builds need a 32 GB+ machine or CI.
- Expect a first full build of 8–15 hours and incremental builds of 5–30 minutes.
- Smart App Control must be off on the build machine. It blocks the unsigned helper binaries depot_tools downloads. See docs/building.md.

## C2. Chromium version policy
- Pin a single **Stable** tag in `chromium_version.txt`.
- Rebase at most once per Stable major, and always for security releases (minor bumps) once v1 ships.
- Upstream patches are hooks only: a few lines that call into `//bhahma`. Logic never lives in a patch.

## C3. Compatibility
- Do not modify `extensions/`, `chrome/browser/extensions/` behaviour or `chrome/browser/themes/`. The only exception is the single component-loader hook named in the PAL and GUARD designs.
- Chrome Web Store installs must keep working. Do not remove CRX verification or the webstore install flow.
- Do not change web-exposed behaviour: no UA string changes, and no Blink feature flags that change web compat.

## C4. No Google service keys
- The build has no Google API keys. Sign-in, sync and any feature that needs keys are disabled and hidden, not shown broken.

## C5. Security
- Site isolation stays on.
- AWS credentials are never written to disk by Bhahma. They are fetched from AWS CLI v2 on demand, held in memory for the request only, and never logged.
- Subprocesses are only ever `aws` (resolved on `PATH`), with arguments passed as an argument vector, never through a shell string.

## C6. Resource budget for Bhahma's own features
- With AWS mode off, Bhahma features add 0 extra processes and no timers.
- With AWS mode on and the side panel closed, they add no subprocesses and no polling.
- No Bhahma feature may cause network traffic unless the user takes an action that implies it.

## C7. Platform
- v1 targets Windows x64 only.
