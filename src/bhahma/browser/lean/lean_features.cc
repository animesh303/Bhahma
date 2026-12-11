// Copyright 2026 The Bhahma Authors.

#include "bhahma/browser/lean/lean_features.h"

#include "bhahma/browser/lean/lean_catalog.h"

namespace bhahma::lean {

std::vector<base::FeatureList::FeatureOverrideInfo> GetFeatureOverrides() {
  std::vector<base::FeatureList::FeatureOverrideInfo> overrides;
  for (const LeanItem& item : GetLeanCatalog()) {
    if (item.kind != Kind::kFeature) {
      continue;
    }
    overrides.emplace_back(std::cref(*item.feature),
                           item.feature_enabled
                               ? base::FeatureList::OVERRIDE_ENABLE_FEATURE
                               : base::FeatureList::OVERRIDE_DISABLE_FEATURE);
  }
  return overrides;
}

}  // namespace bhahma::lean
