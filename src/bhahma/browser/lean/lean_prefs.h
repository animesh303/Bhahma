// Copyright 2026 The Bhahma Authors.
//
// Default pref overrides from the lean catalog (LEAN-T2). Called by hook patch
// 0002 at the end of local-state and user-profile pref registration.

#ifndef BHAHMA_BROWSER_LEAN_LEAN_PREFS_H_
#define BHAHMA_BROWSER_LEAN_LEAN_PREFS_H_

#include "bhahma/browser/lean/lean_catalog.h"

class PrefRegistrySimple;

namespace bhahma::lean {

// Sets the Bhahma default for every catalog pref in `scope` that `registry`
// has registered. Only defaults change: a value the user (or policy) has set
// still wins. A catalog pref that is not registered is skipped with a warning;
// the LeanPrefs browser test turns that into a failure.
void OverrideDefaultPrefs(PrefRegistrySimple* registry, Scope scope);

}  // namespace bhahma::lean

#endif  // BHAHMA_BROWSER_LEAN_LEAN_PREFS_H_
