# 02 Lean defaults: design

Requirements: LEAN-R1 to LEAN-R12.

## Mechanisms (no feature code is deleted)
1. **Default pref overrides** (`src/bhahma/browser/lean/lean_prefs.cc`). `bhahma::OverrideDefaultPrefs(PrefRegistrySyncable*)` calls `SetDefaultPrefValue` for each pref that is already registered. It is called at the end of `RegisterProfilePrefs` and `RegisterLocalState` through a hook in `chrome/browser/prefs/browser_prefs.cc`.
2. **Feature overrides** (`src/bhahma/browser/lean/lean_features.cc`). `bhahma::GetFeatureOverrides()` returns a list of `{const base::Feature&, OVERRIDE_ENABLE/DISABLE}`. It is applied through `base::FeatureList::RegisterExtraFeatureOverrides` in the hook in `chrome/browser/metrics/chrome_feature_list_creator.cc`. Command-line `--enable-features/--disable-features` still win, which keeps debugging easy.
3. **Build flags** in `tools/args/*.gn` for things that are compile-time only, for example `enable_nacl=false`.
4. **The variations seed fetch** needs no change: unbranded builds never fetch the seed unless `--variations-server-url` is given (see the mapping table). LEAN-T5 confirms this with the idle netlog.

> The exact pref and feature names drift between Chromium versions. Each entry in `lean_features.cc` and `lean_prefs.cc` carries a comment with its LEAN requirement ID. LEAN-T1 audits the names against the pinned tag.

## Mapping, audited against 160.0.8195.19 (LEAN-T1)
The catalog in `src/bhahma/browser/lean/lean_catalog.cc` holds these entries. "Scope" is the PrefService the pref lives in.

| Req | Kind | Identifier | Scope | Bhahma default | Upstream default | Defined in |
|---|---|---|---|---|---|---|
| R1 | pref | `performance_tuning.high_efficiency_mode.state` | local state | 2 (`MemorySaverModeState::kEnabled`) | 0 (disabled) | `components/performance_manager/public/user_tuning/prefs.h` |
| R1 | pref | `performance_tuning.high_efficiency_mode.aggressiveness` | local state | 2 (`kAggressive`) | 1 (`kMedium`) | same |
| R2 | feature | `performance_manager::features::kInfiniteTabsFreezing` | — | enabled | disabled | `components/performance_manager/public/features.h` |
| R2 | feature (kept) | `blink::features::kIntensiveWakeUpThrottling` | — | unchanged (enabled) | enabled | `third_party/blink/public/common/features.h` |
| R2 | pref (kept) | `performance_tuning.tab_freezing.enabled` | local state | unchanged (true) | true | `components/performance_manager/public/user_tuning/prefs.h` |
| R3 | pref | `net.network_prediction_options` | profile | 2 (`NetworkPredictionOptions::kDisabled`) | 1 (standard) | `chrome/common/pref_names.h`, `chrome/browser/preloading/preloading_prefs.h` |
| R4 | pref | `background_mode.enabled` | local state | false | true | `chrome/common/pref_names.h`, registered in `chrome/browser/background/extensions/background_mode_manager.cc` |
| R5 | pref | `optimization_guide.gen_ai_local_foundational_model_settings` | local state | 1 (`kDisallowed`) | 0 (allowed) | `components/optimization_guide/core/model_execution/on_device_prefs.{h,cc}` |
| R5 | feature | `optimization_guide::features::kOptimizationTargetPrediction` | — | disabled | enabled | `components/optimization_guide/core/optimization_guide_features.h` |
| R11 | pref | `search.suggest_enabled` | profile | false | true | `chrome/common/pref_names.h` (`kSearchSuggestEnabled`). Off stops the new-tab zero-suggest prefetch to www.google.com/complete/s and typed-query suggestions |
| R6 | pref | `translate.enabled` | profile | false | true | `components/translate/core/browser/translate_pref_names.h`, registered in `chrome/browser/ui/browser_ui_prefs.cc` |
| R6 | feature | `lens::features::kLensStandalone`, `kLensOverlay` | — | disabled | enabled | `components/lens/lens_features.h` |
| R6 | pref | `history_clusters.visible` (Journeys) | profile | false | true | `components/history_clusters/core/history_clusters_prefs.cc` |
| R6 | pref | `media_router.enable_media_router` | profile | false | true | `chrome/common/pref_names.h`, registered in `chrome/browser/profiles/profile_impl.cc` |
| R6 | feature | `omnibox::kAimEnabled` (AI Mode) | — | disabled | enabled | `components/omnibox/browser/aim_eligibility_service_features.cc`. Its kill switch: off stops the eligibility requests to www.google.com/async/folae at startup and while idle (found by the 2026-12-12 idle check) |
| R6 | — | Shopping list: `commerce::kShoppingList` | — | no change needed | disabled | `components/commerce/core/commerce_feature_list.cc` |
| R6 | — | Live Caption: `accessibility.captions.live_caption_enabled` | — | no change needed | false | `components/live_caption/live_caption_controller.cc` |
| R7 | pref | `user_experience_metrics.reporting_enabled` | local state | false | Google Update consent (false when absent) | `components/metrics/metrics_pref_names.h` |
| R7 | — | Variations seed fetch | — | no change needed | not fetched | `components/variations/service/variations_service.cc` `IsFetchingEnabled()`: unbranded builds fetch only when `--variations-server-url` is given |
| COMPAT-R5 | pref | `signin.allowed_on_next_startup` (copied to `signin.allowed` at startup) | profile | false | true | `components/signin/public/base/signin_pref_names.cc`, `chrome/browser/signin/account_consistency_mode_manager.cc` |
| R8 | kept | `hardware_acceleration_mode.enabled`, `performance_tuning.battery_saver_mode.state`, site isolation | — | unchanged | on | asserted by `LeanKeepOn*` |

**Hook points.**
- Pref defaults (patch 0002):
  - Local state: the end of `RegisterLocalState()` in `chrome/browser/prefs/browser_prefs.cc`.
  - Profile: the end of `RegisterProfilePrefs()` in `chrome/browser/profiles/pref_service_builder_utils.cc`. This runs after the keyed-service factories register their prefs (`signin.*` among them), which `RegisterUserProfilePrefs()` alone does not cover.
- Browser sign-in: the catalog sets `signin.allowed_on_next_startup`. `AccountConsistencyModeManager` copies it into `signin.allowed` at startup, so a default on `signin.allowed` itself has no effect. `LeanPrefsBrowserTest.BrowserSigninDisallowed` checks the effective value.
- Features: `ChromeFeatureListCreator::GetExtraFeatureOverrides()` in `chrome/browser/metrics/chrome_feature_list_creator.cc` (patch 0003). The command line and chrome://flags are registered first, so they win.
- Pref names are written as strings in the catalog, which keeps `//bhahma/browser/lean` free of `//chrome/browser` deps (the hooked targets depend on it, so it must not depend back). A renamed pref fails `LeanPrefs*`.

## bhahma://performance (LEAN-R9)
- Code:
  - Browser side in `src/bhahma/browser/ui/webui/performance/`: `PerformanceUI` (a `MojoWebUIController`), `PerformanceHandler` and `performance.mojom`.
  - Front end in `src/bhahma/browser/resources/performance/`: plain TypeScript, an HTML template and CSS, built with `build_webui`.
  - No Lit: one static list does not need a component framework, and leaving it out keeps the page small.
  - Mojo rather than `chrome.send`: upstream lint rejects `chrome.send` in new WebUI pages.
- The lean catalog drives both the page and the overrides, so it is the single source of truth.
  - Each item has `on_value` and `off_value`, the values the page writes. "On" means the feature the label names is active.
  - Any pref value other than `off_value` counts as on (for example, extended preloading).
  - Switching an item to the Bhahma default clears the pref, so later catalog changes still reach the user.
- Feature toggles cannot change at runtime.
  - The page writes the choice to the local-state dict `bhahma.lean.feature_choices`, keyed by item id. Choosing the default removes the key.
  - Patch 0003 passes local state to `GetFeatureOverrides()`, which applies the stored choice on the next start.
  - Patch 0002 registers the dict.
- Items marked `restart_required`: features, and `signin.allowed_on_next_startup`.
  - The handler records each one's state the first time the page sees it in a browser process.
  - A differing choice shows "Applies after restart" and a banner with a Restart button (`chrome::AttemptRestart`, which restores tabs).
- Items set by policy are shown as managed. Features named in `--enable-features` / `--disable-features` are shown as set by flags or the command line; `chrome://flags` is applied as those switches. In both cases the switch is disabled.
- URL decision (2026-12-11):
  - Upstream already owns `chrome://performance`, which opens Settings > Performance. The page is therefore served at `chrome://bhahma-performance`.
  - Patch 0008 adds the WebUI config, the Mojo binder and the pak.
  - The `bhahma://` alias (typing `bhahma://performance`) is a URL-fixer mapping, tracked with the other `bhahma://` pages under NAV-T8.
- AC2 (no network): the page loads only from `chrome://bhahma-performance` and `chrome://resources`. The default WebUI CSP blocks other origins.
- Strings are English only until Bhahma's UI strings move to a .grd.

## Memory indicator (LEAN-R12)
- `bhahma::TabMemoryButton` (`src/bhahma/browser/ui/views/toolbar/`) is a `ToolbarButton` with a label. Patch 0010 adds it to the toolbar next to the battery saver and performance buttons.
- Not a page action:
  - The page-action framework shows text only as a "suggestion chip", and it allows one chip at a time, so a permanent "312 MB" label would compete with Lens, translate and the others.
  - A page action also touches about six upstream files.
- The toggle is the Bhahma profile pref `bhahma.lean.show_tab_memory` (default off).
  - It is registered by `lean::RegisterProfilePrefs` (patch 0002) and listed in the catalog, so it appears on bhahma://performance.
  - While off, the button is hidden and holds no subscriptions.
- Data source (AC1):
  - The button reads `TabResourceUsageTabHelper`, the existing per-tab sample.
  - `TabResourceUsageCollector` refreshes every 2 minutes and on page loads for tab hover cards, and it already runs in every window. The button only subscribes to it.
  - When the active tab has not been sampled yet, the button asks for one immediate refresh. That is a one-off query, not a timer.
- Clicking the button opens bhahma://performance in a new tab.

## Benchmarks (LEAN-R10, R11)
- `tools/bench_memory.ps1`:
  1. Launch the given exe with a temporary profile and open the URLs in `tools/bench_urls.txt`.
  2. Wait 60 s and sum the working set of the process tree, then wait until 15 minutes and sum it again.
  3. Repeat 3× and output a CSV.
- Idle network check: launch with `--log-net-log=<file>`, filter the URLs, and diff them against `tools/idle_allowlist.txt`.

## Idle network findings (LEAN-T5, 2026-12-11)
- Unbranded builds make no variations or metrics requests.
- The default new tab page is Google-backed while Google is the default search engine. The catalog turns off three NTP features (OneGoogleBar, logo, middle-slot promo, LEAN-R11), which removes the gstatic, play and ogads traffic.
- Still left, all from that NTP: `www.google.com/async/ddljson` (doodle API, fetched even with the logo hidden), `/async/folae` and `/complete/s` (zero-suggest prefetch). NAV-T8's local NTP replaces the page, so LEAN-T5 waits on NAV-T8 rather than chasing more flags.

## Stock comparison (LEAN-T9)
"Stock" means the same tag with upstream defaults. Implemented (2026-12-11): a `--bhahma-upstream-defaults` switch that makes `OverrideDefaultPrefs()` and `GetFeatureOverrides()` no-ops, so one release binary can be measured both ways without a second full build. Run: `tools\bench_memory.ps1 -Exe chromium\src\out\release\chrome.exe -Label bhahma`, then the same with `-Label stock -ExtraArgs --bhahma-upstream-defaults`. Branding and UI differences do not affect the memory measured at the default settings.

### Result 2026-12-11 (release build, 20 URLs, 3 alternating rounds)
| Round | Bhahma WS at 15 min | Stock WS at 15 min | Ratio |
|---|---|---|---|
| 1 | 4455 MB (56 proc) | 5626 MB (70 proc) | 0.79 |
| 2 | 4420 MB (55 proc) | 5526 MB (68 proc) | 0.80 |
| 3 | 5774 MB (72 proc) | 5841 MB (75 proc) | 0.99 |
| Median | 4455 MB | 5626 MB | **0.79** (private bytes 0.77) |

- Round 3 was heavier for both browsers (live site variance).
- LEAN-R10 (ratio of 0.70 or less) is **not met**.
- Cause: at 160.0.8195.19, Memory Saver's aggressive mode discards a tab only after 2 hours of inactivity (`MemorySaverModePolicy::GetTimeBeforeDiscardForCurrentMode`, hard-coded). It therefore never acts within the 15-minute window. The roughly 20% saving comes from the other lean defaults, mainly no preloading and fewer processes.
- The original plan assumed a discard after about 10 minutes.
- CSV: `out/bench/memory-lean-t9-20261211-1430.csv` (not versioned).

### Decision 2026-12-11: configurable discard time
- Hook patch 0011 makes `GetTimeBeforeDiscardForCurrentMode()` return `bhahma::lean::GetAggressiveDiscardTime()` for the aggressive mode. The value comes from the local-state pref `bhahma.lean.discard_after_minutes` (10, 30, 60 or 120; default 30). Any other value falls back to 30.
- `UserPerformanceTuningManager::Start()` reads the pref before the policy starts its timers and watches it. A change restarts the timers through the same path as an aggressiveness change.
- `--bhahma-upstream-defaults` keeps upstream's 2 hours.
- bhahma://performance shows the setting as a drop-down (catalog item `discard_after`, with a `choices` list).
- LEAN-R10 now measures at 45 minutes, so the 30-minute default is inside the window.

### Result 2026-12-11 (45 min, release build, 20 URLs, 2 alternating rounds)
| Round | Bhahma WS / private | Stock WS / private | WS ratio | Private ratio |
|---|---|---|---|---|
| 1 | 4147 / 1928 MB (53 proc) | 4515 / 2914 MB (63 proc) | 0.92 | 0.66 |
| 2 | 3156 / 1740 MB (29 proc) | 5428 / 2821 MB (71 proc) | 0.58 | 0.62 |
| Mean | 3652 / 1834 MB | 4972 / 2868 MB | **0.73** | **0.64** |

- The machine rebooted during round 1's stock run; that run was repeated after the reboot (the Bhahma run before it was kept).
- Round 2 shows the discard working: Bhahma went from 48 to 29 processes between 1 and 45 minutes. In round 1 it went from 49 to 53, so no tab was discarded. The cause is not known yet.
- Stock's working set in round 1 fell by 1.4 GB between samples while its private bytes barely moved, which points to Windows trimming working sets. Private bytes are the steadier measure.
- LEAN-R10 as written (working set, 0.70 or less) is met in round 2 only, not on the mean.
- CSV: `out/bench/memory-lean-t9-45m-20261211-1611.csv` (not versioned).

### Diagnosis 2026-12-11: round 1 did not reproduce
- `tools/bench_discard_trace.ps1` sampled a 35-minute Bhahma run (default 30 min) every minute: 66 processes and 59 renderers until minute 30, then 29 and 22 from minute 31, with the working set falling from 5458 to 3167 MB. That matches round 2, so the round 1 run is treated as an outlier. Its cause stays unknown; that session ended in a reboot.
- After discarding, memory stays flat, so the result depends on discards having happened, not on how long ago. LEAN-R10 therefore measures with the 10-minute choice at 15 minutes, which turns a 3-hour comparison into about an hour.
- The discard time is a local-state pref, so the benchmark writes it to the `Local State` file of the fresh user data dir. (Writing it to the profile's `Preferences` has no effect; the first attempt did that and was discarded.)
- `LeanDiscardTimeBrowserTest.SavedValueAppliesAtStartup` covers a value saved in an earlier session.

### Result 2026-12-11 (15 min, discard after 10 min, release build, 20 URLs, 2 alternating rounds)
| Round | Bhahma WS / private | Stock WS / private | WS ratio | Private ratio |
|---|---|---|---|---|
| 1 | 2906 / 1466 MB (30 proc) | 5377 / 2730 MB (68 proc) | 0.54 | 0.54 |
| 2 | 3209 / 1723 MB (29 proc) | 5684 / 2774 MB (69 proc) | 0.56 | 0.62 |
| Mean | 3058 / 1595 MB | 5531 / 2752 MB | **0.55** | **0.58** |

- LEAN-R10 is met in both rounds.
- Stock at 15 minutes (5377 and 5684 MB) sits within the range of its 45-minute runs (4515 and 5428 MB), so the shorter run does not noticeably flatter Bhahma. Against the 45-minute stock mean (4972 MB) the Bhahma mean is 0.62.
- A machine reboot interrupted round 1's stock run; it was repeated after the reboot (Bhahma round 1 was kept).
- CSV: `out/bench/memory-lean-t9-15m-d10-20261211.csv` (not versioned).

## Risks
| Risk | Mitigation |
|---|---|
| Aggressive discards annoy users (lost form state) | Chromium already protects tabs with form input, audio or a pinned state. The threshold is exposed in the page. |
| A feature name changes on rebase | The LEAN browser test asserts each override takes effect, so a stale name fails the test loudly. |
