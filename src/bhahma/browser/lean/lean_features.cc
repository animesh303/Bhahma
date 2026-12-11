// Copyright 2026 The Bhahma Authors.

#include "bhahma/browser/lean/lean_features.h"

#include "bhahma/browser/lean/lean_catalog.h"
#include "bhahma/browser/lean/lean_prefs.h"
#include "components/prefs/pref_service.h"

namespace bhahma::lean {

std::vector<base::FeatureList::FeatureOverrideInfo> GetFeatureOverrides(
    const PrefService* local_state) {
  std::vector<base::FeatureList::FeatureOverrideInfo> overrides;
  if (UseUpstreamDefaults()) {
    return overrides;
  }
  for (const LeanItem& item : GetLeanCatalog()) {
    if (item.kind != Kind::kFeature) {
      continue;
    }
    bool enabled = item.feature_enabled;
    if (local_state) {
      enabled = GetFeatureChoice(*local_state, item).value_or(enabled);
    }
    overrides.emplace_back(std::cref(*item.feature),
                           enabled
                               ? base::FeatureList::OVERRIDE_ENABLE_FEATURE
                               : base::FeatureList::OVERRIDE_DISABLE_FEATURE);
  }
  return overrides;
}

}  // namespace bhahma::lean
