// Copyright 2026 The Bhahma Authors.
//
// Navigation UI defaults (specs/03-navigation-ui). Chromium 160 ships vertical
// tabs (NAV-T1 spike), so the rail (NAV-R1) is upstream's vertical tab strip,
// turned on and collapsed by default rather than a Bhahma view.

#ifndef BHAHMA_BROWSER_NAV_NAV_PREFS_H_
#define BHAHMA_BROWSER_NAV_NAV_PREFS_H_

class PrefRegistrySimple;

namespace bhahma::nav {

// Upstream profile prefs, spelled as strings so this target needs no //chrome
// dependency. NavDefaultsBrowserTest fails if a name stops matching.
inline constexpr char kVerticalTabsEnabledPref[] = "vertical_tabs.enabled";
inline constexpr char kVerticalTabsCollapsedPref[] =
    "vertical_tabs.collapsed_state";
inline constexpr char kCtrlTabMruPref[] = "browser.ctrl_tab_mru";
// NAV-R9: keyboard link hints, a Bhahma pref (off by default).
inline constexpr char kLinkHintsPref[] = "bhahma.nav.link_hints";

// Registers Bhahma's navigation prefs. Called by hook patch 0002.
void RegisterProfilePrefs(PrefRegistrySimple* registry);

// Sets Bhahma's navigation defaults on the profile registry. Call after every
// service has registered its prefs. Does nothing under
// --bhahma-upstream-defaults.
void OverrideDefaultPrefs(PrefRegistrySimple* registry);

// NAV-R7: whether chrome://newtab opens Bhahma's local NTP
// (chrome://bhahma-ntp) rather than Chromium's. False under
// --bhahma-upstream-defaults. Called by hook patch 0013 in search.cc.
bool UseLocalNtp();

}  // namespace bhahma::nav

#endif  // BHAHMA_BROWSER_NAV_NAV_PREFS_H_
