// Copyright 2026 The Bhahma Authors.
//
// Default pref overrides from the lean catalog (LEAN-T2). Called by hook patch
// 0002 at the end of local-state and user-profile pref registration.

#ifndef BHAHMA_BROWSER_LEAN_LEAN_PREFS_H_
#define BHAHMA_BROWSER_LEAN_LEAN_PREFS_H_

#include <optional>

#include "base/time/time.h"

#include "bhahma/browser/lean/lean_catalog.h"

class PrefRegistrySimple;
class PrefService;

namespace bhahma::lean {

// Sets the Bhahma default for every catalog pref in `scope` that `registry`
// has registered. Only defaults change: a value the user (or policy) has set
// still wins. A catalog pref that is not registered is skipped with a warning;
// the LeanPrefs browser test turns that into a failure.
void OverrideDefaultPrefs(PrefRegistrySimple* registry, Scope scope);

// Local-state dict of the user's choices for kFeature items, keyed by item id.
// Features cannot change at runtime, so bhahma://performance writes here and
// GetFeatureOverrides() reads it on the next start.
inline constexpr char kFeatureChoicesPref[] = "bhahma.lean.feature_choices";

// Profile pref behind the toolbar memory indicator (LEAN-R12).
inline constexpr char kShowTabMemoryPref[] = "bhahma.lean.show_tab_memory";

// Local-state pref: minutes an inactive tab waits before aggressive Memory
// Saver discards it (LEAN-R1). Upstream hard-codes 2 hours. One of
// kDiscardAfterMinutesChoices.
inline constexpr char kDiscardAfterMinutesPref[] =
    "bhahma.lean.discard_after_minutes";
inline constexpr int kDefaultDiscardAfterMinutes = 30;
inline constexpr int kDiscardAfterMinutesChoices[] = {10, 30, 60, 120};

// The aggressive Memory Saver discard time. Hook patch 0011 makes
// MemorySaverModePolicy use it; UserPerformanceTuningManager calls
// UpdateAggressiveDiscardTime() at start and whenever the pref changes, on the
// UI thread. With --bhahma-upstream-defaults it stays at upstream's 2 hours.
base::TimeDelta GetAggressiveDiscardTime();
void UpdateAggressiveDiscardTime(const PrefService& local_state);

// Register Bhahma's own local-state and profile prefs. Called by hook patch
// 0002, before OverrideDefaultPrefs().
void RegisterLocalStatePrefs(PrefRegistrySimple* registry);
void RegisterProfilePrefs(PrefRegistrySimple* registry);

// The user's stored choice for a kFeature item, if any.
std::optional<bool> GetFeatureChoice(const PrefService& local_state,
                                     const LeanItem& item);
// Stores a choice; std::nullopt clears it (back to the Bhahma default).
void SetFeatureChoice(PrefService& local_state,
                      const LeanItem& item,
                      std::optional<bool> on);

}  // namespace bhahma::lean

#endif  // BHAHMA_BROWSER_LEAN_LEAN_PREFS_H_
