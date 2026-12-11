// Copyright 2026 The Bhahma Authors.
//
// Environment classification of AWS profiles (GUARD-R1). Pure C++20, no
// //base. The regex engine is injected (PatternMatcher), so this file has no
// RE2 dependency: the browser passes a case-insensitive RE2 search
// (//bhahma/browser/guardrails), unit tests pass std::regex.

#ifndef BHAHMA_COMPONENTS_AWS_ENV_CLASSIFIER_H_
#define BHAHMA_COMPONENTS_AWS_ENV_CLASSIFIER_H_

#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "bhahma/components/aws/aws_profile.h"

namespace bhahma::aws {

enum class AwsEnv { kUnknown, kDev, kStaging, kProd };

// A user-defined rule from bhahma://settings/aws: profiles whose name or
// account ID matches `pattern` (case-insensitive search) are `env`.
struct EnvRule {
  std::string pattern;
  AwsEnv env = AwsEnv::kUnknown;

  bool operator==(const EnvRule&) const = default;
};

// "prod", "staging", "dev" or "unknown".
std::string_view EnvName(AwsEnv env);

// Parses an env name as written in bhahma_env or a rule. Case-insensitive;
// accepts the canonical names and common synonyms (production, prd, live;
// stage, stg, uat; development, test, sandbox). "unknown" and anything else
// give nullopt.
std::optional<AwsEnv> ParseEnvName(std::string_view name);

// The default rules: prod|prd|live -> prod, stag|stg|uat -> staging.
std::vector<EnvRule> DefaultEnvRules();

// Returns true if `pattern` matches anywhere in `text`, case-insensitively.
// Must return false (not crash) for an invalid pattern.
using PatternMatcher =
    std::function<bool(std::string_view pattern, std::string_view text)>;

// GUARD-R1, in order:
//   1. the profile's bhahma_env key, if it names an env;
//   2. the first rule whose pattern matches the profile name or account ID;
//   3. kUnknown.
AwsEnv ClassifyProfile(const AwsProfile& profile,
                       const std::vector<EnvRule>& rules,
                       const PatternMatcher& matcher);

}  // namespace bhahma::aws

#endif  // BHAHMA_COMPONENTS_AWS_ENV_CLASSIFIER_H_
