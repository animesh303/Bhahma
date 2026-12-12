// Copyright 2026 The Bhahma Authors.

#include "bhahma/browser/aws/aws_mode.h"

#include "bhahma/browser/guardrails/env_rules.h"

#include "components/prefs/pref_registry_simple.h"
#include "components/prefs/pref_service.h"

namespace bhahma::aws {

void RegisterProfilePrefs(PrefRegistrySimple* registry) {
  registry->RegisterBooleanPref(kAwsModeEnabledPref, false);
  registry->RegisterBooleanPref(kLinkifyArnsPref, true);
  registry->RegisterBooleanPref(kConsoleGuardrailsPref, true);
  guardrails::RegisterEnvRulesPrefs(registry);  // GUARD-T1
  registry->RegisterDictionaryPref(kPanelCliHistoryPref);
  registry->RegisterDictionaryPref(kCostCachePref);
  registry->RegisterListPref(kContainersPref);  // CONT-T6
  registry->RegisterIntegerPref(kContainersNextIdPref, 1);
  registry->RegisterListPref(kContainersPendingDeletePref);
}

bool IsAwsModeEnabled(const PrefService& profile_prefs) {
  return profile_prefs.GetBoolean(kAwsModeEnabledPref);
}

}  // namespace bhahma::aws
