// Copyright 2026 The Bhahma Authors.

#include "bhahma/browser/guardrails/env_rules.h"

#include <optional>
#include <string>

#include "components/prefs/pref_registry_simple.h"
#include "components/prefs/pref_service.h"
#include "third_party/re2/src/re2/re2.h"

namespace bhahma::guardrails {

namespace {

re2::RE2::Options Re2Options() {
  re2::RE2::Options options;
  options.set_case_sensitive(false);
  options.set_log_errors(false);
  options.set_max_mem(1 << 20);
  return options;
}

}  // namespace

void RegisterEnvRulesPrefs(PrefRegistrySimple* registry) {
  registry->RegisterListPref(kEnvRulesPref,
                             EnvRulesToValue(aws::DefaultEnvRules()));
}

base::ListValue EnvRulesToValue(const std::vector<aws::EnvRule>& rules) {
  base::ListValue list;
  for (const aws::EnvRule& rule : rules) {
    base::DictValue entry;
    entry.Set("pattern", rule.pattern);
    entry.Set("env", std::string(aws::EnvName(rule.env)));
    list.Append(std::move(entry));
  }
  return list;
}

std::vector<aws::EnvRule> EnvRulesFromValue(const base::ListValue& list) {
  std::vector<aws::EnvRule> rules;
  for (const base::Value& item : list) {
    const base::DictValue* entry = item.GetIfDict();
    if (!entry) {
      continue;
    }
    const std::string* pattern = entry->FindString("pattern");
    const std::string* env = entry->FindString("env");
    if (!pattern || pattern->empty() || !env) {
      continue;
    }
    std::optional<aws::AwsEnv> parsed = aws::ParseEnvName(*env);
    if (!parsed && *env != "unknown") {
      continue;
    }
    rules.push_back({*pattern, parsed.value_or(aws::AwsEnv::kUnknown)});
  }
  return rules;
}

std::vector<aws::EnvRule> GetEnvRules(const PrefService& prefs) {
  return EnvRulesFromValue(prefs.GetList(kEnvRulesPref));
}

void SetEnvRules(PrefService& prefs, const std::vector<aws::EnvRule>& rules) {
  prefs.SetList(kEnvRulesPref, EnvRulesToValue(rules));
}

bool IsValidPattern(std::string_view pattern) {
  re2::RE2 re(pattern, Re2Options());
  return re.ok();
}

bool Re2Search(std::string_view pattern, std::string_view text) {
  re2::RE2 re(pattern, Re2Options());
  if (!re.ok()) {
    return false;
  }
  return re2::RE2::PartialMatch(text, re);
}

aws::AwsEnv ClassifyProfile(const aws::AwsProfile& profile,
                            const PrefService& prefs) {
  return aws::ClassifyProfile(profile, GetEnvRules(prefs), &Re2Search);
}

}  // namespace bhahma::guardrails
