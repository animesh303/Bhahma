// Copyright 2026 The Bhahma Authors.
//
// Feature overrides from the lean catalog (LEAN-T3). Hook patch 0003 appends
// them in ChromeFeatureListCreator::GetExtraFeatureOverrides. The command line
// and chrome://flags are applied first, so they still win.

#ifndef BHAHMA_BROWSER_LEAN_LEAN_FEATURES_H_
#define BHAHMA_BROWSER_LEAN_LEAN_FEATURES_H_

#include <vector>

#include "base/feature_list.h"

class PrefService;

namespace bhahma::lean {

// One override per kFeature catalog item: the user's choice stored in
// `local_state` by bhahma://performance if there is one, else the Bhahma
// default. `local_state` may be null (catalog defaults only).
std::vector<base::FeatureList::FeatureOverrideInfo> GetFeatureOverrides(
    const PrefService* local_state);

}  // namespace bhahma::lean

#endif  // BHAHMA_BROWSER_LEAN_LEAN_FEATURES_H_
