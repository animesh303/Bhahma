# Spec changelog

Newest first. Every scope or requirement change gets an entry with the affected IDs.

## 2026-12-12
- LEAN-R6: AI Mode in the address bar (`omnibox::kAimEnabled`) is off by default and listed on bhahma://performance. The 10-minute idle check found its eligibility requests to www.google.com/async/folae after the new tab page stopped all other Google traffic.
- NAV-R4 AC1: Focus mode applies to one window while it is open and is not saved; the hidden toolbar's shortcuts keep working. Built through a Focus mode flag on WindowFeatureController (hook patch 0014), so the window lays out as in fullscreen; the edge reveal is an event monitor, not overlay views. The command is in patch 0012.
- NAV-R7 / NAV-T8: the local NTP is built; chrome://newtab is pointed at it by hook patch 0013 (search.cc), not by replacing the WebUI config. Plain TypeScript instead of Lit.
- LEAN-R11: search suggestions (`search.suggest_enabled`) are off by default and listed on bhahma://performance as an optional feature. Chromium's location bar prefetched Google suggestions for an empty query on every new tab.
- NAV-R5 AC1: Ctrl+K opens the palette everywhere except while the user is typing in the location bar, where Chromium's behaviour stays. A location bar that only has focus, as on a new tab, does not count.
- NAV design: the palette is built (see "Palette as built"). Ctrl+K becomes command `IDC_BHAHMA_COMMAND_PALETTE` (patch 0012); its WebUI is registered by patch 0008, now covering all Bhahma WebUI pages.

## 2026-12-11 (night)
- NAV-R1/NAV-T2/NAV-T3: spike NAV-T1 found vertical tabs and split view shipped in 160.0.8195.19. The rail is upstream's vertical tab strip, on and collapsed by default (//bhahma/browser/nav through hook patch 0002); no Bhahma rail view or BrowserView patch. Collapsed width is upstream's 56 px, not 48.
- NAV-R3 AC1: the single row is the toolbar alone, Chromium's 49 px at 100%, not 40 px; a toolbar restyle is out of M2.
- NAV-R6/NAV-T7: split view is upstream and always on in normal windows; no override needed.
- LEAN-R10: measured 5 minutes after the discard time, with the 10-minute choice (15-minute runs) instead of the default at 45 minutes. Memory after discarding does not depend on when discarding starts, and the change cuts a comparison from about 3 hours to about 1.

## 2026-12-11 (evening)
- PANEL-R2 AC4 design: history redaction covers any option whose name contains secret, password or token (the earlier `--password*` prefix rule missed `--master-user-password`), plus `--cli-input-yaml` and `configure set` secrets. AC2: typed input must start with `aws`.
- GUARD-R4: `deploy`, `execute` (CloudFormation deploy and change sets) and `s3 rb` count as mutating; `... help` never does.
- PAL-R3 design: services.json is embedded in the binary at build time (embed_json.py) and parsed on first use, instead of a grit resource, so //bhahma/components/aws stays free of //base. The catalog lives in components/aws/resources/.
- LEAN-R1 AC3: the aggressive Memory Saver discard time is a Bhahma setting (10 min, 30 min, 1 h, 2 h; default 30 min) instead of upstream's fixed 2 hours. Hook patch 0011.
- LEAN-R10: the benchmark measures at 45 minutes instead of 15, so the 30-minute discard time can act.

## 2026-12-11
- CONT-R3/CONT-R8: spike CONT-T1 passed. Containers use fixed storage partitions in regular tabs, with hook patches 0005 (noopener popups) and 0006 (new tabs from links). The CONT-R8 profile fallback is not needed. ADR 0002 updated.
- LEAN-R11: the default NTP is Google-backed. Its remaining idle requests are left to NAV-T8 (local NTP); LEAN-T5 is blocked on it. Three NTP kill switches were added to the lean catalog.
- LEAN design: the browser sign-in default is set on `signin.allowed_on_next_startup`, which Chromium copies into `signin.allowed` at startup.
- COMPAT-R4: branding done with a placeholder logo. Product strings are rebranded at sync time by tools/apply_branding.py (message IDs remapped in every translation file), not by maintaining forked .grd files. Install constants (data dir, ProgIDs, URL scheme, CLSIDs) come from patch 0007.
- LEAN-R9: bhahma://performance is served as chrome://bhahma-performance, because upstream owns chrome://performance. Typed bhahma://<page> maps to chrome://bhahma-<page> (patch 0009). The page uses Mojo and plain TypeScript, not chrome.send or Lit. Feature choices persist in local state (`bhahma.lean.feature_choices`) and apply on the next start.
- LEAN-R12: the memory indicator is a toolbar button, not a page action. Page actions show text only as one shared suggestion chip. Its toggle (`bhahma.lean.show_tab_memory`) is in the lean catalog and on bhahma://performance.
- Patch numbering: hook patches are numbered in series order (0001, 0002, ...), not by the area-based numbers in early designs.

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
