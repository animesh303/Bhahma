// Copyright 2026 The Bhahma Authors.
//
// GUARD-T1 proof (GUARD-R1 AC1): bhahma_unittests --gtest_filter=EnvClassifier*
// The browser's RE2 matcher and the rules pref are covered by
// //bhahma/browser/guardrails:unit_tests (EnvClassifierPrefs*).

#include "bhahma/components/aws/env_classifier.h"

#include <regex>
#include <string>

#include "testing/gtest/include/gtest/gtest.h"

namespace bhahma::aws {
namespace {

// Test-only matcher. The browser uses RE2 (std::regex is not used in shipped
// code). Every pattern in these tests is valid.
bool StdRegexSearch(std::string_view pattern, std::string_view text) {
  const std::regex re(std::string(pattern), std::regex::icase);
  return std::regex_search(std::string(text), re);
}

AwsProfile Profile(std::string name,
                   std::string account_id = "",
                   std::string env_hint = "") {
  AwsProfile p;
  p.name = std::move(name);
  p.account_id = std::move(account_id);
  p.env_hint = std::move(env_hint);
  return p;
}

AwsEnv Classify(const AwsProfile& profile,
                const std::vector<EnvRule>& rules = DefaultEnvRules()) {
  return ClassifyProfile(profile, rules, &StdRegexSearch);
}

TEST(EnvClassifierTest, Names) {
  EXPECT_EQ(EnvName(AwsEnv::kProd), "prod");
  EXPECT_EQ(EnvName(AwsEnv::kStaging), "staging");
  EXPECT_EQ(EnvName(AwsEnv::kDev), "dev");
  EXPECT_EQ(EnvName(AwsEnv::kUnknown), "unknown");
  EXPECT_EQ(ParseEnvName("PROD"), AwsEnv::kProd);
  EXPECT_EQ(ParseEnvName(" production "), AwsEnv::kProd);
  EXPECT_EQ(ParseEnvName("uat"), AwsEnv::kStaging);
  EXPECT_EQ(ParseEnvName("Stage"), AwsEnv::kStaging);
  EXPECT_EQ(ParseEnvName("sandbox"), AwsEnv::kDev);
  EXPECT_EQ(ParseEnvName("unknown"), std::nullopt);
  EXPECT_EQ(ParseEnvName(""), std::nullopt);
  EXPECT_EQ(ParseEnvName("qa-ish"), std::nullopt);
}

// The default regexes: prod|prd|live -> prod, stag|stg|uat -> staging.
TEST(EnvClassifierTest, DefaultRules) {
  const struct {
    const char* name;
    const char* account;
    AwsEnv env;
  } kCases[] = {
      {"acme-prod", "", AwsEnv::kProd},
      {"PRD-admin", "", AwsEnv::kProd},
      {"live_payments", "", AwsEnv::kProd},
      {"acme-staging", "", AwsEnv::kStaging},
      {"stg", "", AwsEnv::kStaging},
      {"UAT-readonly", "", AwsEnv::kStaging},
      {"acme-dev", "", AwsEnv::kUnknown},  // No default rule for dev.
      {"default", "", AwsEnv::kUnknown},
      {"sandbox", "123456789012", AwsEnv::kUnknown},
  };
  for (const auto& c : kCases) {
    SCOPED_TRACE(c.name);
    EXPECT_EQ(Classify(Profile(c.name, c.account)), c.env);
  }
}

// 1. bhahma_env beats every rule.
TEST(EnvClassifierTest, ConfigKeyWins) {
  EXPECT_EQ(Classify(Profile("acme-prod", "", "dev")), AwsEnv::kDev);
  EXPECT_EQ(Classify(Profile("sandbox", "", "production")), AwsEnv::kProd);
  EXPECT_EQ(Classify(Profile("stg", "", "prod")), AwsEnv::kProd);
  // An unrecognised bhahma_env value falls through to the rules.
  EXPECT_EQ(Classify(Profile("acme-prod", "", "whatever")), AwsEnv::kProd);
  EXPECT_EQ(Classify(Profile("acme", "", "unknown")), AwsEnv::kUnknown);
}

// 2. Rules apply in order; the first match wins; account IDs match too.
TEST(EnvClassifierTest, RulesInOrderOnNameOrAccount) {
  const std::vector<EnvRule> rules = {
      {"^111111111111$", AwsEnv::kProd},
      {"-dev$", AwsEnv::kDev},
      {"prod", AwsEnv::kStaging},  // Deliberately odd: proves order matters.
      {"prod", AwsEnv::kProd},
  };
  EXPECT_EQ(Classify(Profile("anything", "111111111111"), rules),
            AwsEnv::kProd);
  EXPECT_EQ(Classify(Profile("team-DEV", "222222222222"), rules),
            AwsEnv::kDev);
  EXPECT_EQ(Classify(Profile("acme-prod"), rules), AwsEnv::kStaging);
  EXPECT_EQ(Classify(Profile("other", "222222222222"), rules),
            AwsEnv::kUnknown);
  // No rules at all: unknown, unless the config says otherwise.
  EXPECT_EQ(Classify(Profile("acme-prod"), {}), AwsEnv::kUnknown);
  EXPECT_EQ(Classify(Profile("acme", "", "staging"), {}), AwsEnv::kStaging);
}

// 3. A matcher that rejects a pattern (invalid regex) just skips the rule.
TEST(EnvClassifierTest, RejectedPatternIsSkipped) {
  const std::vector<EnvRule> rules = {{"(bad", AwsEnv::kProd},
                                      {"acme", AwsEnv::kDev}};
  PatternMatcher strict = [](std::string_view pattern, std::string_view text) {
    return pattern != "(bad" && StdRegexSearch(pattern, text);
  };
  EXPECT_EQ(ClassifyProfile(Profile("acme"), rules, strict), AwsEnv::kDev);
  EXPECT_EQ(ClassifyProfile(Profile("acme"), rules, PatternMatcher()),
            AwsEnv::kUnknown);
}

}  // namespace
}  // namespace bhahma::aws
