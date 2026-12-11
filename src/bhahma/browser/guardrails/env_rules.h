// Copyright 2026 The Bhahma Authors.
//
// GUARD-R1 in the browser: the user's environment rules (pref
// bhahma.aws.env_rules, edited on bhahma://settings/aws) and a classifier that
// runs them with RE2, case-insensitively. The precedence logic lives in the
// pure //bhahma/components/aws:env_classifier.

#ifndef BHAHMA_BROWSER_GUARDRAILS_ENV_RULES_H_
#define BHAHMA_BROWSER_GUARDRAILS_ENV_RULES_H_

#include <string_view>
#include <vector>

#include "base/values.h"
#include "bhahma/components/aws/env_classifier.h"

class PrefRegistrySimple;
class PrefService;

namespace bhahma::guardrails {

// A list of {"pattern": string, "env": "prod"|"staging"|"dev"|"unknown"}.
// Defaults to aws::DefaultEnvRules().
inline constexpr char kEnvRulesPref[] = "bhahma.aws.env_rules";

void RegisterEnvRulesPrefs(PrefRegistrySimple* registry);

base::ListValue EnvRulesToValue(const std::vector<aws::EnvRule>& rules);
// Entries without a pattern or with an unknown env name are dropped.
std::vector<aws::EnvRule> EnvRulesFromValue(const base::ListValue& list);

std::vector<aws::EnvRule> GetEnvRules(const PrefService& prefs);
void SetEnvRules(PrefService& prefs, const std::vector<aws::EnvRule>& rules);

// Case-insensitive RE2 search. False for an invalid pattern.
bool Re2Search(std::string_view pattern, std::string_view text);
bool IsValidPattern(std::string_view pattern);

// The profile's environment under the rules in `prefs`.
aws::AwsEnv ClassifyProfile(const aws::AwsProfile& profile,
                            const PrefService& prefs);

}  // namespace bhahma::guardrails

#endif  // BHAHMA_BROWSER_GUARDRAILS_ENV_RULES_H_
