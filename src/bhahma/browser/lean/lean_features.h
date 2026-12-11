// Copyright 2026 The Bhahma Authors.
//
// Feature overrides from the lean catalog (LEAN-T3). Hook patch 0003 appends
// them in ChromeFeatureListCreator::GetExtraFeatureOverrides. The command line
// and chrome://flags are applied first, so they still win.

#ifndef BHAHMA_BROWSER_LEAN_LEAN_FEATURES_H_
#define BHAHMA_BROWSER_LEAN_LEAN_FEATURES_H_

#include <vector>

#include "base/feature_list.h"

namespace bhahma::lean {

std::vector<base::FeatureList::FeatureOverrideInfo> GetFeatureOverrides();

}  // namespace bhahma::lean

#endif  // BHAHMA_BROWSER_LEAN_LEAN_FEATURES_H_
