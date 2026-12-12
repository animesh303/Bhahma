# 02 Lean defaults: requirements

Prefix `LEAN`. Milestone M1. Constraints: C3, C4, C6.

The principle: anything that costs RAM, CPU, disk or network without a direct user action is **off by default**. Anything that saves resources is **on by default**. Every item can be toggled.

### LEAN-R1 Memory Saver on
WHEN a new profile is created THEN Memory Saver SHALL be enabled in its aggressive mode.
- AC1: A fresh-profile pref check shows Memory Saver enabled and the aggressive mode selected.
- AC2: A background tab left idle for longer than the threshold is discarded (browser test with a mock clock).
- AC3: The threshold is a user setting on bhahma://performance with the choices 10 minutes, 30 minutes, 1 hour and 2 hours. It defaults to 30 minutes and a change applies without a restart.

### LEAN-R2 Background throttling on
The browser SHALL freeze eligible background tabs and apply intensive wake-up throttling to them by default.
- AC1: The relevant features are enabled in `chrome://version` (command-line or field-trial view) or a feature-state check.

### LEAN-R3 Network prediction off
WHEN a new profile is created THEN network prediction, preloading and prefetch SHALL be disabled.
- AC1: The preload pref is "no preloading" on a fresh profile.

### LEAN-R4 No background running after close
The "Continue running background apps when the browser is closed" setting SHALL default to off.
- AC1: Closing all windows ends every browser process within 5 s when no downloads are active.

### LEAN-R5 No on-device AI model downloads
The browser SHALL NOT download Optimization Guide or on-device foundation models unless the user enables them.
- AC1: There is no `OptGuideOnDeviceModel` directory (or equivalent) in a fresh profile after 10 minutes idle.

### LEAN-R6 Optional Google-service features off
Translate, Lens, Shopping/price tracking, Journeys/history clusters, Live Caption, Media Router/Cast and AI Mode in the address bar SHALL default to off.
- AC1: Each one is off in a fresh profile. Turning it on in bhahma://performance makes it work.

### LEAN-R7 Telemetry and variations off
UMA metrics reporting, crash upload and the variations seed fetch SHALL be off, and no consent prompt SHALL appear.
- AC1: The netlog over 10 minutes of idle shows no requests to `clientservices.googleapis.com` or `update.googleapis.com/service/update2` for variations.

### LEAN-R8 Resource-saving features stay on
Hardware acceleration, Energy Saver (on battery) and full site isolation SHALL remain enabled by default.
- AC1: `chrome://gpu` shows hardware acceleration enabled, and the site isolation policy is unchanged.

### LEAN-R9 bhahma://performance page
The browser SHALL provide `bhahma://performance` listing every LEAN-controlled item. Each item has its current state, a toggle, and a one-line note on its cost.
- AC1: Each toggle writes its pref or feature and takes effect, either immediately or after a "restart required" notice.
- AC2: The page loads with no network requests.

### LEAN-R10 Memory target
WHILE 20 tabs from the benchmark URL set have been open for 5 minutes longer than the discard time THEN the total browser working set SHALL be ≤ 70% of stock Chromium at the same tag with default settings, measured at the same point.
- AC1: `tools/bench_memory.ps1 -SecondSampleSec 900 -DiscardAfterMinutes 10` for Bhahma, and `-SecondSampleSec 900 -ExtraArgs --bhahma-upstream-defaults` for stock, report the ratio (shared with PKG-R4). Bhahma and stock alternate over 3 rounds and the median ratio counts: one ad-heavy page that is not discarded can move a single round by 0.3 (2026-12-12, docs/benchmarks/160.0.1.0.md). Using the 10-minute choice (LEAN-R1 AC3) keeps a run to 15 minutes: memory after discarding does not depend on when discarding starts (design.md, LEAN-T9 results).

### LEAN-R11 Idle network silence
WHILE the browser is idle on the local NTP for 10 minutes THEN it SHALL make no requests to Google services, except Safe Browsing list updates and component updates for security-relevant components.
- AC1: A netlog capture reviewed against an allowlist.

### LEAN-R12 Per-tab memory indicator (optional)
WHERE the "Show tab memory" toggle is on (off by default) the toolbar SHALL show the active tab's memory, using existing PerformanceManager data.
- AC1: Turning it on adds no new timers more frequent than the existing PerformanceManager cadence.
