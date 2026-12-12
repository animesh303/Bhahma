// Copyright 2026 The Bhahma Authors.

#include "bhahma/browser/update/update_prefs.h"

#include "base/time/time.h"
#include "components/prefs/pref_registry_simple.h"

namespace bhahma::update {

void RegisterLocalStatePrefs(PrefRegistrySimple* registry) {
  registry->RegisterBooleanPref(kCheckEnabledPref, true);
  registry->RegisterStringPref(kManifestUrlPref, BHAHMA_UPDATE_MANIFEST_URL);
  registry->RegisterTimePref(kLastCheckPref, base::Time());
  registry->RegisterStringPref(kLatestVersionPref, std::string());
  registry->RegisterStringPref(kLatestUrlPref, std::string());
}

}  // namespace bhahma::update
