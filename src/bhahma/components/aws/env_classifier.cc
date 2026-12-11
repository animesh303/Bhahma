// Copyright 2026 The Bhahma Authors.

#include "bhahma/components/aws/env_classifier.h"

#include <string>

namespace bhahma::aws {

namespace {

std::string Lower(std::string_view s) {
  std::string out(s);
  for (char& c : out) {
    if (c >= 'A' && c <= 'Z') {
      c = static_cast<char>(c - 'A' + 'a');
    }
  }
  return out;
}

std::string_view Trim(std::string_view s) {
  while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) {
    s.remove_prefix(1);
  }
  while (!s.empty() && (s.back() == ' ' || s.back() == '\t')) {
    s.remove_suffix(1);
  }
  return s;
}

}  // namespace

std::string_view EnvName(AwsEnv env) {
  switch (env) {
    case AwsEnv::kProd:
      return "prod";
    case AwsEnv::kStaging:
      return "staging";
    case AwsEnv::kDev:
      return "dev";
    case AwsEnv::kUnknown:
      break;
  }
  return "unknown";
}

std::optional<AwsEnv> ParseEnvName(std::string_view name) {
  const std::string n = Lower(Trim(name));
  if (n == "prod" || n == "production" || n == "prd" || n == "live") {
    return AwsEnv::kProd;
  }
  if (n == "staging" || n == "stage" || n == "stg" || n == "uat") {
    return AwsEnv::kStaging;
  }
  if (n == "dev" || n == "development" || n == "test" || n == "sandbox") {
    return AwsEnv::kDev;
  }
  return std::nullopt;
}

std::vector<EnvRule> DefaultEnvRules() {
  return {{"prod|prd|live", AwsEnv::kProd},
          {"stag|stg|uat", AwsEnv::kStaging}};
}

AwsEnv ClassifyProfile(const AwsProfile& profile,
                       const std::vector<EnvRule>& rules,
                       const PatternMatcher& matcher) {
  if (std::optional<AwsEnv> env = ParseEnvName(profile.env_hint)) {
    return *env;
  }
  for (const EnvRule& rule : rules) {
    if (rule.pattern.empty() || !matcher) {
      continue;
    }
    if (matcher(rule.pattern, profile.name) ||
        (!profile.account_id.empty() &&
         matcher(rule.pattern, profile.account_id))) {
      return rule.env;
    }
  }
  return AwsEnv::kUnknown;
}

}  // namespace bhahma::aws
