// Copyright 2026 The Bhahma Authors.

#include "bhahma/browser/lean/lean_prefs.h"

#include <algorithm>

#include "base/logging.h"
#include "base/values.h"
#include "bhahma/browser/update/update_prefs.h"
#include "components/prefs/pref_registry_simple.h"
#include "components/prefs/pref_service.h"
#include "components/prefs/pref_store.h"
#include "components/prefs/scoped_user_pref_update.h"

namespace bhahma::lean {

namespace {

constexpr base::TimeDelta kUpstreamAggressiveDiscardTime = base::Hours(2);

// Read and written on the UI thread only (see lean_prefs.h).
constinit base::TimeDelta g_aggressive_discard_time =
    base::Minutes(kDefaultDiscardAfterMinutes);

}  // namespace

base::TimeDelta GetAggressiveDiscardTime() {
  return UseUpstreamDefaults() ? kUpstreamAggressiveDiscardTime
                               : g_aggressive_discard_time;
}

void UpdateAggressiveDiscardTime(const PrefService& local_state) {
  int minutes = local_state.GetInteger(kDiscardAfterMinutesPref);
  // Only the offered choices; anything else (a hand-edited Local State) falls
  // back to the default.
  if (!std::ranges::contains(kDiscardAfterMinutesChoices, minutes)) {
    minutes = kDefaultDiscardAfterMinutes;
  }
  g_aggressive_discard_time = base::Minutes(minutes);
}

void OverrideDefaultPrefs(PrefRegistrySimple* registry, Scope scope) {
  if (UseUpstreamDefaults()) {
    return;
  }
  for (const LeanItem& item : GetLeanCatalog()) {
    if (item.kind != Kind::kPref || item.scope != scope) {
      continue;
    }
    const base::Value* current = nullptr;
    if (!registry->defaults()->GetValue(item.pref_name, &current)) {
      LOG(WARNING) << "Bhahma lean item " << item.id << ": pref "
                   << item.pref_name << " is not registered";
      continue;
    }
    base::Value value = item.value_type == ValueType::kBool
                            ? base::Value(item.default_value != 0)
                            : base::Value(item.default_value);
    if (value.type() != current->type()) {
      LOG(WARNING) << "Bhahma lean item " << item.id << ": pref "
                   << item.pref_name << " has an unexpected type";
      continue;
    }
    registry->SetDefaultPrefValue(item.pref_name, std::move(value));
  }
}

void RegisterLocalStatePrefs(PrefRegistrySimple* registry) {
  registry->RegisterDictionaryPref(kFeatureChoicesPref);
  registry->RegisterIntegerPref(kDiscardAfterMinutesPref,
                                kDefaultDiscardAfterMinutes);
  update::RegisterLocalStatePrefs(registry);
}

void RegisterProfilePrefs(PrefRegistrySimple* registry) {
  registry->RegisterBooleanPref(kShowTabMemoryPref, false);
}

std::optional<bool> GetFeatureChoice(const PrefService& local_state,
                                     const LeanItem& item) {
  return local_state.GetDict(kFeatureChoicesPref).FindBool(item.id);
}

void SetFeatureChoice(PrefService& local_state,
                      const LeanItem& item,
                      std::optional<bool> on) {
  ScopedDictPrefUpdate update(&local_state, kFeatureChoicesPref);
  if (on.has_value()) {
    update->Set(item.id, *on);
  } else {
    update->Remove(item.id);
  }
}

}  // namespace bhahma::lean
