// Copyright 2026 The Bhahma Authors.
//
// GUARD-T1 proof, browser part: the rules pref and the RE2 matcher.
// bhahma_unittests --gtest_filter=EnvClassifier*

#include "bhahma/browser/guardrails/env_rules.h"

#include "components/prefs/testing_pref_service.h"
#include "testing/gtest/include/gtest/gtest.h"

namespace bhahma::guardrails {
namespace {

using aws::AwsEnv;
using aws::AwsProfile;
using aws::EnvRule;

AwsProfile Profile(std::string name,
                   std::string account_id = "",
                   std::string env_hint = "") {
  AwsProfile p;
  p.name = std::move(name);
  p.account_id = std::move(account_id);
  p.env_hint = std::move(env_hint);
  return p;
}

class EnvClassifierPrefsTest : public testing::Test {
 protected:
  void SetUp() override { RegisterEnvRulesPrefs(prefs_.registry()); }
  TestingPrefServiceSimple prefs_;
};

TEST_F(EnvClassifierPrefsTest, DefaultRulesInPref) {
  EXPECT_EQ(GetEnvRules(prefs_), aws::DefaultEnvRules());
  EXPECT_EQ(ClassifyProfile(Profile("ACME-Prod"), prefs_), AwsEnv::kProd);
  EXPECT_EQ(ClassifyProfile(Profile("acme-uat"), prefs_), AwsEnv::kStaging);
  EXPECT_EQ(ClassifyProfile(Profile("acme-dev"), prefs_), AwsEnv::kUnknown);
  EXPECT_EQ(ClassifyProfile(Profile("acme-prod", "", "dev"), prefs_),
            AwsEnv::kDev);
}

TEST_F(EnvClassifierPrefsTest, UserRulesRoundTrip) {
  const std::vector<EnvRule> rules = {{"^9{12}$", AwsEnv::kProd},
                                      {"-dev$", AwsEnv::kDev},
                                      {"x", AwsEnv::kUnknown}};
  SetEnvRules(prefs_, rules);
  EXPECT_EQ(GetEnvRules(prefs_), rules);
  EXPECT_EQ(ClassifyProfile(Profile("a", "999999999999"), prefs_),
            AwsEnv::kProd);
  EXPECT_EQ(ClassifyProfile(Profile("team-DEV"), prefs_), AwsEnv::kDev);
  // The defaults are gone once the user replaces the list.
  EXPECT_EQ(ClassifyProfile(Profile("acme-prod"), prefs_), AwsEnv::kUnknown);
}

TEST_F(EnvClassifierPrefsTest, InvalidPatternsAndEntriesAreSkipped) {
  base::ListValue list;
  list.Append(base::DictValue().Set("pattern", "(unclosed").Set("env", "prod"));
  list.Append(base::DictValue().Set("pattern", "acme").Set("env", "bogus"));
  list.Append(base::DictValue().Set("env", "prod"));
  list.Append("not a dict");
  list.Append(base::DictValue().Set("pattern", "acme").Set("env", "staging"));
  prefs_.SetList(kEnvRulesPref, std::move(list));
  ASSERT_EQ(GetEnvRules(prefs_).size(), 2u);
  EXPECT_FALSE(IsValidPattern("(unclosed"));
  EXPECT_TRUE(IsValidPattern("prod|prd"));
  EXPECT_FALSE(Re2Search("(unclosed", "(unclosed"));
  EXPECT_EQ(ClassifyProfile(Profile("acme"), prefs_), AwsEnv::kStaging);
}

}  // namespace
}  // namespace bhahma::guardrails
