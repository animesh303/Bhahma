// Copyright 2026 The Bhahma Authors.
//
// Local-state prefs of the update notifier (PKG-R5).

#ifndef BHAHMA_BROWSER_UPDATE_UPDATE_PREFS_H_
#define BHAHMA_BROWSER_UPDATE_UPDATE_PREFS_H_

class PrefRegistrySimple;

namespace bhahma::update {

// The daily check; a bhahma://performance switch (lean catalog
// "update_check").
inline constexpr char kCheckEnabledPref[] = "bhahma.update.check_enabled";
// The release manifest's URL. The default comes from the GN arg
// bhahma_update_manifest_url, empty in dev builds (no check at all).
inline constexpr char kManifestUrlPref[] = "bhahma.update.manifest_url";
inline constexpr char kLastCheckPref[] = "bhahma.update.last_check";
// From the last good manifest.
inline constexpr char kLatestVersionPref[] = "bhahma.update.latest_version";
inline constexpr char kLatestUrlPref[] = "bhahma.update.latest_url";

void RegisterLocalStatePrefs(PrefRegistrySimple* registry);

}  // namespace bhahma::update

#endif  // BHAHMA_BROWSER_UPDATE_UPDATE_PREFS_H_
