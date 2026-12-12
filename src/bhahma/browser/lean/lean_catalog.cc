// Copyright 2026 The Bhahma Authors.

#include "bhahma/browser/lean/lean_catalog.h"

#include <iterator>

#include "base/command_line.h"
#include "base/no_destructor.h"
#include "bhahma/browser/lean/lean_prefs.h"
#include "components/lens/lens_features.h"
#include "components/omnibox/browser/aim_eligibility_service_features.h"
#include "components/optimization_guide/core/optimization_guide_features.h"
#include "components/performance_manager/public/features.h"
#include "components/search/ntp_features.h"

namespace bhahma::lean {

namespace {

// Values copied from upstream enums, checked against the pinned tag by the
// audit in specs/02-lean-defaults/design.md (LEAN-T1):
//   performance_manager::user_tuning::prefs::MemorySaverModeState::kEnabled
constexpr int kMemorySaverEnabled = 2;
//   ...::MemorySaverModeAggressiveness::kAggressive
constexpr int kMemorySaverAggressive = 2;
//   ...::MemorySaverModeState::kDisabled
constexpr int kMemorySaverDisabled = 0;
//   ...::MemorySaverModeAggressiveness::kMedium (the upstream default)
constexpr int kMemorySaverMedium = 1;
//   NetworkPredictionOptions::kDisabled (chrome/browser/preloading)
constexpr int kNetworkPredictionDisabled = 2;
//   NetworkPredictionOptions::kDefault (the upstream default, same as
//   kStandard)
constexpr int kNetworkPredictionDefault = 1;
//   GenAILocalFoundationalModelEnterprisePolicySettings::kAllowed
constexpr int kOnDeviceModelAllowed = 0;
//   GenAILocalFoundationalModelEnterprisePolicySettings::kDisallowed
constexpr int kOnDeviceModelDisallowed = 1;

std::vector<LeanItem> BuildCatalog() {
  std::vector<LeanItem> items;

  // LEAN-R1: Memory Saver on, aggressive.
  items.push_back({
      .id = "memory_saver",
      .requirement = "LEAN-R1",
      .label = "Memory Saver",
      .cost_note = "Frees memory from inactive tabs; they reload when opened.",
      .kind = Kind::kPref,
      .scope = Scope::kLocalState,
      .pref_name = "performance_tuning.high_efficiency_mode.state",
      .value_type = ValueType::kInt,
      .default_value = kMemorySaverEnabled,
      .on_value = kMemorySaverEnabled,
      .off_value = kMemorySaverDisabled,
  });
  items.push_back({
      .id = "memory_saver_aggressiveness",
      .requirement = "LEAN-R1",
      .label = "Memory Saver: aggressive",
      .cost_note = "Discards inactive tabs sooner, saving the most memory.",
      .kind = Kind::kPref,
      .scope = Scope::kLocalState,
      .pref_name = "performance_tuning.high_efficiency_mode.aggressiveness",
      .value_type = ValueType::kInt,
      .default_value = kMemorySaverAggressive,
      .on_value = kMemorySaverAggressive,
      .off_value = kMemorySaverMedium,
  });

  // LEAN-R1: how long an inactive tab waits before aggressive Memory Saver
  // discards it. Upstream hard-codes 2 hours (hook patch 0011).
  items.push_back({
      .id = "discard_after",
      .requirement = "LEAN-R1",
      .label = "Discard inactive tabs after",
      .cost_note = "Shorter saves more memory; a discarded tab reloads when "
                   "you return to it. Applies to aggressive Memory Saver.",
      .kind = Kind::kPref,
      .scope = Scope::kLocalState,
      .pref_name = kDiscardAfterMinutesPref,
      .value_type = ValueType::kInt,
      .default_value = kDefaultDiscardAfterMinutes,
      .choices = {std::begin(kDiscardAfterMinutesChoices),
                  std::end(kDiscardAfterMinutesChoices)},
  });

  // LEAN-R2: freeze background tabs (intensive wake-up throttling is already
  // on upstream; LeanKeepOn asserts it).
  items.push_back({
      .id = "background_tab_freezing",
      .requirement = "LEAN-R2",
      .label = "Freeze background tabs",
      .cost_note = "Stops CPU use in background tabs, apart from brief "
                   "periodic wake-ups.",
      .kind = Kind::kFeature,
      .feature = &performance_manager::features::kInfiniteTabsFreezing,
      .feature_enabled = true,
      .restart_required = true,
  });

  // LEAN-R3: no network prediction or preloading.
  items.push_back({
      .id = "network_prediction",
      .requirement = "LEAN-R3",
      .label = "Preload pages",
      .cost_note = "Uses network, CPU and memory for pages you may never "
                   "open.",
      .kind = Kind::kPref,
      .scope = Scope::kProfile,
      .pref_name = "net.network_prediction_options",
      .value_type = ValueType::kInt,
      .default_value = kNetworkPredictionDisabled,
      .on_value = kNetworkPredictionDefault,
      .off_value = kNetworkPredictionDisabled,
  });

  // LEAN-R4: no background running after the last window closes.
  items.push_back({
      .id = "background_mode",
      .requirement = "LEAN-R4",
      .label = "Keep running in the background",
      .cost_note = "Keeps browser processes alive after you close every "
                   "window.",
      .kind = Kind::kPref,
      .scope = Scope::kLocalState,
      .pref_name = "background_mode.enabled",
      .value_type = ValueType::kBool,
      .default_value = 0,
  });

  // PKG-R5: the daily "Update available" check. One small GET a day, and
  // only in builds with a release manifest URL (none in dev builds).
  items.push_back({
      .id = "update_check",
      .requirement = "PKG-R5",
      .label = "Check for updates",
      .cost_note = "Fetches a small release file once a day to show "
                   "\"Update available\" in the menu. Never installs "
                   "anything.",
      .kind = Kind::kPref,
      .scope = Scope::kLocalState,
      .pref_name = "bhahma.update.check_enabled",
      .value_type = ValueType::kBool,
      .default_value = 1,
  });

  // LEAN-R5: no on-device AI or prediction model downloads.
  items.push_back({
      .id = "on_device_ai_model",
      .requirement = "LEAN-R5",
      .label = "On-device AI model",
      .cost_note = "Downloads a multi-GB model and uses GPU memory to run it.",
      .kind = Kind::kPref,
      .scope = Scope::kLocalState,
      .pref_name = "optimization_guide.gen_ai_local_foundational_model_settings",
      .value_type = ValueType::kInt,
      .default_value = kOnDeviceModelDisallowed,
      .on_value = kOnDeviceModelAllowed,
      .off_value = kOnDeviceModelDisallowed,
  });
  items.push_back({
      .id = "optimization_guide_models",
      .requirement = "LEAN-R5",
      .label = "Optimization Guide prediction models",
      .cost_note = "Downloads and runs machine-learning models in the "
                   "background.",
      .kind = Kind::kFeature,
      .feature = &optimization_guide::features::kOptimizationTargetPrediction,
      .feature_enabled = false,
      .restart_required = true,
  });

  // LEAN-R6: optional Google-service features off.
  // LEAN-R11: search suggestions send what is typed in the location bar to
  // the search engine, and on a new tab Chromium prefetches suggestions for an
  // empty query (www.google.com/complete/s), even while idle.
  items.push_back({
      .id = "search_suggestions",
      .requirement = "LEAN-R11",
      .label = "Search suggestions in the address bar",
      .cost_note = "Sends what you type, and an empty query on each new tab, "
                   "to your search engine.",
      .kind = Kind::kPref,
      .scope = Scope::kProfile,
      .pref_name = "search.suggest_enabled",
      .value_type = ValueType::kBool,
      .default_value = 0,
  });
  // LEAN-R6: AI Mode in the address bar. While it is on, Chromium asks
  // www.google.com/async/folae whether the profile is eligible, at startup and
  // again while idle. kAimEnabled is its kill switch.
  items.push_back({
      .id = "ai_mode",
      .requirement = "LEAN-R6",
      .label = "AI Mode in the address bar",
      .cost_note = "Checks your eligibility with Google at startup and in the "
                   "background.",
      .kind = Kind::kFeature,
      .feature = &omnibox::kAimEnabled,
      .feature_enabled = false,
      .restart_required = true,
  });
  items.push_back({
      .id = "translate",
      .requirement = "LEAN-R6",
      .label = "Offer to translate pages",
      .cost_note = "Runs language detection on every page you load.",
      .kind = Kind::kPref,
      .scope = Scope::kProfile,
      .pref_name = "translate.enabled",
      .value_type = ValueType::kBool,
      .default_value = 0,
  });
  items.push_back({
      .id = "lens",
      .requirement = "LEAN-R6",
      .label = "Google Lens",
      .cost_note = "Adds Lens entry points and uploads screenshots when used.",
      .kind = Kind::kFeature,
      .feature = &lens::features::kLensStandalone,
      .feature_enabled = false,
      .restart_required = true,
  });
  items.push_back({
      .id = "lens_overlay",
      .requirement = "LEAN-R6",
      .label = "Google Lens overlay",
      .cost_note = "Adds the Lens overlay and its preloaded resources.",
      .kind = Kind::kFeature,
      .feature = &lens::features::kLensOverlay,
      .feature_enabled = false,
      .restart_required = true,
  });
  items.push_back({
      .id = "journeys",
      .requirement = "LEAN-R6",
      .label = "Journeys in history",
      .cost_note = "Clusters your history in the background.",
      .kind = Kind::kPref,
      .scope = Scope::kProfile,
      .pref_name = "history_clusters.visible",
      .value_type = ValueType::kBool,
      .default_value = 0,
  });
  items.push_back({
      .id = "media_router",
      .requirement = "LEAN-R6",
      .label = "Cast (Media Router)",
      .cost_note = "Scans the local network for cast devices.",
      .kind = Kind::kPref,
      .scope = Scope::kProfile,
      .pref_name = "media_router.enable_media_router",
      .value_type = ValueType::kBool,
      .default_value = 0,
  });

  // LEAN-R7: no metrics reporting. (Unbranded builds never fetch the
  // variations seed; see design.md.)
  items.push_back({
      .id = "metrics_reporting",
      .requirement = "LEAN-R7",
      .label = "Send usage statistics",
      .cost_note = "Uploads usage and crash reports.",
      .kind = Kind::kPref,
      .scope = Scope::kLocalState,
      .pref_name = "user_experience_metrics.reporting_enabled",
      .value_type = ValueType::kBool,
      .default_value = 0,
  });

  // LEAN-R11: the default new tab page stays off Google's servers while idle.
  // (M2 replaces it with Bhahma's local NTP; these cover the meantime.)
  items.push_back({
      .id = "ntp_google_bar",
      .requirement = "LEAN-R11",
      .label = "Google bar on the new tab page",
      .cost_note = "Fetches the Google account bar and its scripts on every new "
                   "tab.",
      .kind = Kind::kFeature,
      .feature = &ntp_features::kNtpOneGoogleBar,
      .feature_enabled = false,
      .restart_required = true,
  });
  items.push_back({
      .id = "ntp_doodle",
      .requirement = "LEAN-R11",
      .label = "Google logo and doodles on the new tab page",
      .cost_note = "Fetches the daily doodle from Google.",
      .kind = Kind::kFeature,
      .feature = &ntp_features::kNtpLogo,
      .feature_enabled = false,
      .restart_required = true,
  });
  items.push_back({
      .id = "ntp_promos",
      .requirement = "LEAN-R11",
      .label = "Promotions on the new tab page",
      .cost_note = "Fetches promotional messages from Google.",
      .kind = Kind::kFeature,
      .feature = &ntp_features::kNtpMiddleSlotPromo,
      .feature_enabled = false,
      .restart_required = true,
  });

  // LEAN-R12: optional toolbar indicator of the active tab's memory. A
  // Bhahma pref, registered by RegisterProfilePrefs().
  items.push_back({
      .id = "tab_memory_indicator",
      .requirement = "LEAN-R12",
      .label = "Show tab memory in the toolbar",
      .cost_note = "Shows the active tab's memory from samples the browser "
                   "already takes; adds no timers.",
      .kind = Kind::kPref,
      .scope = Scope::kProfile,
      .pref_name = "bhahma.lean.show_tab_memory",
      .value_type = ValueType::kBool,
      .default_value = 0,
  });

  // CONT-R1: AWS mode, the master switch for every AWS feature. A Bhahma pref,
  // registered by bhahma::aws::RegisterProfilePrefs().
  items.push_back({
      .id = "aws_mode",
      .requirement = "CONT-R1",
      .label = "AWS mode",
      .cost_note = "Reads ~/.aws/config and adds AWS containers, console "
                   "links and tools. Off: no AWS code runs.",
      .kind = Kind::kPref,
      .scope = Scope::kProfile,
      .pref_name = "bhahma.aws.enabled",
      .value_type = ValueType::kBool,
      .default_value = 0,
  });

  // PAL-R7: ARN links, within AWS mode.
  items.push_back({
      .id = "linkify_arns",
      .requirement = "PAL-R7",
      .label = "Underline AWS ARNs in pages (with AWS mode)",
      .cost_note = "Adds a small script to pages while AWS mode is on; it "
                   "scans page text in idle time.",
      .kind = Kind::kPref,
      .scope = Scope::kProfile,
      .pref_name = "bhahma.aws.linkify_arns",
      .value_type = ValueType::kBool,
      .default_value = 1,
  });

  // GUARD-R3: console guardrails, within AWS mode.
  items.push_back({
      .id = "console_guardrails",
      .requirement = "GUARD-R3",
      .label = "Guard destructive AWS console actions (with AWS mode)",
      .cost_note = "Adds a small script to AWS console pages only; in "
                   "production container tabs it watches for confirmation "
                   "dialogs.",
      .kind = Kind::kPref,
      .scope = Scope::kProfile,
      .pref_name = "bhahma.aws.guardrails",
      .value_type = ValueType::kBool,
      .default_value = 1,
  });

  // NAV-R9: keyboard link hints.
  items.push_back({
      .id = "link_hints",
      .requirement = "NAV-R9",
      .label = "Keyboard link hints (press F on a page)",
      .cost_note = "Adds a small script to every page that waits for the F "
                   "key.",
      .kind = Kind::kPref,
      .scope = Scope::kProfile,
      .pref_name = "bhahma.nav.link_hints",
      .value_type = ValueType::kBool,
      .default_value = 0,
  });

  // COMPAT-R5: browser sign-in needs Google API keys a fork does not have.
  items.push_back({
      .id = "browser_signin",
      .requirement = "COMPAT-R5",
      .label = "Browser sign-in",
      .cost_note = "Needs Google API keys, which Bhahma does not ship.",
      .kind = Kind::kPref,
      .scope = Scope::kProfile,
      .pref_name = "signin.allowed_on_next_startup",
      .value_type = ValueType::kBool,
      .default_value = 0,
      .restart_required = true,
  });

  return items;
}

}  // namespace

const std::vector<LeanItem>& GetLeanCatalog() {
  static const base::NoDestructor<std::vector<LeanItem>> catalog(
      BuildCatalog());
  return *catalog;
}

bool UseUpstreamDefaults() {
  return base::CommandLine::ForCurrentProcess()->HasSwitch(
      kUpstreamDefaultsSwitch);
}

const LeanItem* FindLeanItem(std::string_view id) {
  for (const LeanItem& item : GetLeanCatalog()) {
    if (id == item.id) {
      return &item;
    }
  }
  return nullptr;
}

bool IsOnByDefault(const LeanItem& item) {
  if (!item.choices.empty()) {
    // Drop-downs tune a resource saver; list them with the savers.
    return true;
  }
  return item.kind == Kind::kFeature ? item.feature_enabled
                                     : item.default_value == item.on_value;
}

}  // namespace bhahma::lean
