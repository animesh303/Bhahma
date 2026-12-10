# 02 Lean defaults: design

Requirements: LEAN-R1 to LEAN-R12.

## Mechanisms (no feature code is deleted)
1. **Default pref overrides** (`src/bhahma/browser/lean/lean_prefs.cc`). `bhahma::OverrideDefaultPrefs(PrefRegistrySyncable*)` calls `SetDefaultPrefValue` for each pref that is already registered. It is called at the end of `RegisterProfilePrefs` and `RegisterLocalState` through a hook in `chrome/browser/prefs/browser_prefs.cc`.
2. **Feature overrides** (`src/bhahma/browser/lean/lean_features.cc`). `bhahma::GetFeatureOverrides()` returns a list of `{const base::Feature&, OVERRIDE_ENABLE/DISABLE}`. It is applied through `base::FeatureList::RegisterExtraFeatureOverrides` in the hook in `chrome/browser/metrics/chrome_feature_list_creator.cc`. Command-line `--enable-features/--disable-features` still win, which keeps debugging easy.
3. **Build flags** in `tools/args/*.gn` for things that are compile-time only, for example `enable_nacl=false`.
4. **The variations seed fetch is disabled** through the `--disable-field-trial-config` and `--variations-server-url` equivalents, or the pref the pinned version has. The exact mechanism is decided against the pinned tag in LEAN-T5.

> The exact pref and feature names drift between Chromium versions. Each entry in `lean_features.cc` and `lean_prefs.cc` carries a comment with its LEAN requirement ID. LEAN-T1 audits the names against the pinned tag.

## Initial mapping (verify against the pinned tag)
| Req | Pref or feature (candidate names) | Default |
|---|---|---|
| R1 | `performance_tuning.high_efficiency_mode.state` / memory-saver mode pref = aggressive | on |
| R2 | Background tab freezing features, `IntensiveWakeUpThrottling` | on |
| R3 | `net.network_prediction_options` = 2 (no preloading) | off |
| R4 | `background_mode.enabled` (local state) | false |
| R5 | `OptimizationGuideModelDownloading`, `OptimizationGuideOnDeviceModel`, on-device model eligibility prefs | disabled |
| R6 | `translate.enabled`, Lens features, `ShoppingList`, `HistoryJourneys`, `accessibility.captions.live_caption_enabled`, `media_router.enable_media_router` | off |
| R7 | `user_experience_metrics.reporting_enabled` = false. Metrics consent prompts suppressed. Variations fetch disabled. | off |
| R8 | No change (assertion test only) | on |

## bhahma://performance (LEAN-R9)
- WebUI in `src/bhahma/browser/ui/webui/performance/`, written in TypeScript and Lit, with a Mojo page handler.
- A single declarative table, `lean_catalog.cc` (`{id, label, cost_note, kind: pref|feature, key, restart_required}`), drives both the page and the overrides. It is the single source of truth.
- Feature toggles cannot change at runtime, so they are written to a `bhahma.feature_overrides` local-state dict. `GetFeatureOverrides()` reads it on the next start, and the page shows a restart banner.
- Registered through the `chrome_web_ui_configs.cc` hook. `bhahma://` is an alias of the `chrome://` scheme, implemented by mapping the host in the URL fixer and the WebUI controller factory. If aliasing proves invasive, the pages stay at `chrome://bhahma-*`. That decision is recorded here.

## Memory indicator (LEAN-R12)
- A toolbar `PageActionView` reads `performance_manager::user_tuning::UserPerformanceTuningManager` / `ResourceUsageTabHelper` data, which already exists for hover cards.
- When the toggle is off, it is not created at all.

## Benchmarks (LEAN-R10, R11)
- `tools/bench_memory.ps1`:
  1. Launch the given exe with a temporary profile and open the URLs in `tools/bench_urls.txt`.
  2. Wait 60 s and sum the working set of the process tree, then wait until 15 minutes and sum it again.
  3. Repeat 3× and output a CSV.
- Idle network check: launch with `--log-net-log=<file>`, filter the URLs, and diff them against `tools/idle_allowlist.txt`.

## Risks
| Risk | Mitigation |
|---|---|
| Aggressive discards annoy users (lost form state) | Chromium already protects tabs with form input, audio or a pinned state. The threshold is exposed in the page. |
| A feature name changes on rebase | The LEAN browser test asserts each override takes effect, so a stale name fails the test loudly. |
