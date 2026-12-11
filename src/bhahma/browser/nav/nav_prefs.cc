// Copyright 2026 The Bhahma Authors.

#include "bhahma/browser/nav/nav_prefs.h"

#include "base/logging.h"
#include "base/values.h"
#include "bhahma/browser/lean/lean_catalog.h"
#include "components/prefs/pref_registry_simple.h"
#include "components/prefs/pref_store.h"

namespace bhahma::nav {
namespace {

void SetBoolDefault(PrefRegistrySimple* registry, const char* name, bool value) {
  const base::Value* current = nullptr;
  if (!registry->defaults()->GetValue(name, &current) || !current->is_bool()) {
    LOG(WARNING) << "Bhahma nav default: pref " << name
                 << " is not a registered bool";
    return;
  }
  registry->SetDefaultPrefValue(name, base::Value(value));
}

}  // namespace

void RegisterProfilePrefs(PrefRegistrySimple* registry) {
  registry->RegisterBooleanPref(kLinkHintsPref, false);
}

void OverrideDefaultPrefs(PrefRegistrySimple* registry) {
  if (lean::UseUpstreamDefaults()) {
    return;
  }
  // NAV-R1: the vertical rail is the default layout, collapsed to the icon
  // rail. Upstream expands it on hover (vertical_tabs.expand_on_hover, on by
  // default) and the user can switch back in Settings > Appearance.
  SetBoolDefault(registry, kVerticalTabsEnabledPref, true);
  SetBoolDefault(registry, kVerticalTabsCollapsedPref, true);
  // NAV-R8: Ctrl+Tab goes to recently used tabs (Settings > Appearance turns
  // it off). //bhahma/browser/ui/views/mru_tabs adds cycling further back.
  SetBoolDefault(registry, kCtrlTabMruPref, true);
}

bool UseLocalNtp() {
  return !lean::UseUpstreamDefaults();
}

}  // namespace bhahma::nav
