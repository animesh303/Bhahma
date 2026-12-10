// Copyright 2026 The Bhahma Authors.
//
// CONT-T3 proof: bhahma_unittests --gtest_filter=AwsConfigParser*

#include "bhahma/components/aws/aws_config_parser.h"

#include <string>

#include "testing/gtest/include/gtest/gtest.h"

namespace bhahma::aws {
namespace {

bool HasWarningContaining(const AwsConfig& config, const std::string& text) {
  for (const std::string& w : config.warnings) {
    if (w.find(text) != std::string::npos) {
      return true;
    }
  }
  return false;
}

// A realistic config covering every profile type in CONT-R2.
constexpr char kFullConfig[] = R"(# Company AWS config
; semicolon comments too

[default]
region = us-east-1
output = json

[sso-session corp]
sso_start_url = https://corp.awsapps.com/start
sso_region = eu-west-1
sso_registration_scopes = sso:account:access

[profile dev-admin]
sso_session = corp
sso_account_id = 111111111111
sso_role_name = AdministratorAccess
region = eu-west-1
bhahma_env = Dev
bhahma_color = Blue

[profile legacy-sso]
sso_start_url = https://old.awsapps.com/start
sso_region = us-east-1
sso_account_id = 222222222222
sso_role_name = ReadOnly

[profile prod-deploy]
role_arn = arn:aws:iam::333333333333:role/deploy/ProdDeployer
source_profile = dev-admin
region = us-west-2
bhahma_env = prod

[profile vault]
credential_process = aws-vault exec main --json

[profile keys-in-config]
aws_access_key_id = AKIAEXAMPLEEXAMPLE00
aws_secret_access_key = do-not-log-me

[services local-endpoints]
s3 =
  endpoint_url = http://localhost:4566
)";

TEST(AwsConfigParserTest, ParsesAllProfileTypes) {
  AwsConfig config = ParseAwsConfig(kFullConfig);
  ASSERT_EQ(6u, config.profiles.size());
  EXPECT_TRUE(config.warnings.empty()) << config.warnings.front();

  const AwsProfile* def = config.FindProfile("default");
  ASSERT_TRUE(def);
  EXPECT_EQ(AwsProfileType::kOther, def->type);
  EXPECT_EQ("us-east-1", def->region);

  const AwsProfile* dev = config.FindProfile("dev-admin");
  ASSERT_TRUE(dev);
  EXPECT_EQ(AwsProfileType::kSso, dev->type);
  EXPECT_EQ("111111111111", dev->account_id);
  EXPECT_EQ("AdministratorAccess", dev->role_name);
  EXPECT_EQ("eu-west-1", dev->region);
  EXPECT_EQ("corp", dev->sso_session);
  EXPECT_EQ("https://corp.awsapps.com/start", dev->sso_start_url);
  EXPECT_EQ("eu-west-1", dev->sso_region);
  EXPECT_EQ("dev", dev->env_hint);     // Lowercased.
  EXPECT_EQ("blue", dev->color_hint);  // Lowercased.

  const AwsProfile* legacy = config.FindProfile("legacy-sso");
  ASSERT_TRUE(legacy);
  EXPECT_EQ(AwsProfileType::kSso, legacy->type);
  EXPECT_EQ("222222222222", legacy->account_id);
  EXPECT_EQ("ReadOnly", legacy->role_name);
  EXPECT_EQ("https://old.awsapps.com/start", legacy->sso_start_url);

  const AwsProfile* prod = config.FindProfile("prod-deploy");
  ASSERT_TRUE(prod);
  EXPECT_EQ(AwsProfileType::kAssumeRole, prod->type);
  EXPECT_EQ("333333333333", prod->account_id);
  EXPECT_EQ("ProdDeployer", prod->role_name);  // Path stripped.
  EXPECT_EQ("dev-admin", prod->source_profile);
  EXPECT_EQ("prod", prod->env_hint);

  const AwsProfile* vault = config.FindProfile("vault");
  ASSERT_TRUE(vault);
  EXPECT_EQ(AwsProfileType::kCredentialProcess, vault->type);

  const AwsProfile* keys = config.FindProfile("keys-in-config");
  ASSERT_TRUE(keys);
  EXPECT_EQ(AwsProfileType::kStaticKeys, keys->type);

  ASSERT_EQ(1u, config.sso_sessions.size());
  EXPECT_EQ((AwsSsoSession{"corp", "https://corp.awsapps.com/start",
                           "eu-west-1"}),
            config.sso_sessions[0]);

  EXPECT_FALSE(config.FindProfile("local-endpoints"));
  EXPECT_FALSE(config.FindProfile("missing"));
}

TEST(AwsConfigParserTest, ProfilesKeepFileOrder) {
  AwsConfig config = ParseAwsConfig(kFullConfig);
  std::vector<std::string> names;
  for (const AwsProfile& p : config.profiles) {
    names.push_back(p.name);
  }
  EXPECT_EQ((std::vector<std::string>{"default", "dev-admin", "legacy-sso",
                                      "prod-deploy", "vault",
                                      "keys-in-config"}),
            names);
}

TEST(AwsConfigParserTest, WhitespaceCaseAndDelimiters) {
  AwsConfig config = ParseAwsConfig(
      "\xEF\xBB\xBF"  // UTF-8 BOM, as written by some Windows editors.
      "[ profile   spaced  ]\r\n"
      "   Region    =   ap-south-1   \r\n"
      "OUTPUT: text\r\n"
      "role_arn=arn:aws:iam::444444444444:role/Ops\r\n"
      "source_profile = base # not an inline comment\r\n");
  ASSERT_EQ(1u, config.profiles.size());
  const AwsProfile& p = config.profiles[0];
  EXPECT_EQ("spaced", p.name);
  EXPECT_EQ("ap-south-1", p.region);
  EXPECT_EQ("444444444444", p.account_id);
  EXPECT_EQ("Ops", p.role_name);
  // The CLI does not support inline comments: '#' is part of the value.
  EXPECT_EQ("base # not an inline comment", p.source_profile);
}

TEST(AwsConfigParserTest, ProfileDefaultAliasesDefault) {
  AwsConfig config = ParseAwsConfig(
      "[default]\nregion = us-east-1\n[profile default]\nregion = eu-west-1\n");
  ASSERT_EQ(1u, config.profiles.size());
  EXPECT_EQ("eu-west-1", config.profiles[0].region);  // Later value wins.
  EXPECT_TRUE(HasWarningContaining(config, "more than once"));
}

TEST(AwsConfigParserTest, NestedValuesAreIgnored) {
  AwsConfig config = ParseAwsConfig(
      "[profile a]\n"
      "s3 =\n"
      "  max_concurrent_requests = 20\n"
      "  region = should-not-leak\n"
      "region = us-east-2\n");
  ASSERT_EQ(1u, config.profiles.size());
  EXPECT_EQ("us-east-2", config.profiles[0].region);
}

TEST(AwsConfigParserTest, BareSectionIsIgnoredWithWarning) {
  AwsConfig config = ParseAwsConfig("[plain]\nregion = us-east-1\n");
  EXPECT_TRUE(config.profiles.empty());
  EXPECT_TRUE(HasWarningContaining(config, "'profile ' prefix"));
}

TEST(AwsConfigParserTest, ServicesSectionIsIgnoredSilently) {
  AwsConfig config =
      ParseAwsConfig("[services x]\ns3 =\n  endpoint_url = http://h\n");
  EXPECT_TRUE(config.profiles.empty());
  EXPECT_TRUE(config.warnings.empty());
}

TEST(AwsConfigParserTest, MalformedLinesAreReportedAndSkipped) {
  AwsConfig config = ParseAwsConfig(
      "region = before-any-section\n"
      "[profile ok\n"
      "[profile good]\n"
      "this line has no delimiter\n"
      "region = us-east-1\n"
      "[profile ]\n");
  ASSERT_EQ(1u, config.profiles.size());
  EXPECT_EQ("good", config.profiles[0].name);
  EXPECT_EQ("us-east-1", config.profiles[0].region);
  EXPECT_TRUE(HasWarningContaining(config, "line 1: value outside"));
  EXPECT_TRUE(HasWarningContaining(config, "line 2: malformed section"));
  EXPECT_TRUE(HasWarningContaining(config, "line 4: expected 'key = value'"));
}

TEST(AwsConfigParserTest, ReferenceWarnings) {
  AwsConfig config = ParseAwsConfig(
      "[profile a]\nsso_session = nope\nsso_account_id = 555555555555\n"
      "[profile b]\nrole_arn = not-an-arn\nsource_profile = ghost\n");
  ASSERT_EQ(2u, config.profiles.size());
  EXPECT_EQ(AwsProfileType::kSso, config.profiles[0].type);
  EXPECT_EQ("555555555555", config.profiles[0].account_id);
  EXPECT_TRUE(HasWarningContaining(config, "missing [sso-session nope]"));
  EXPECT_EQ(AwsProfileType::kAssumeRole, config.profiles[1].type);
  EXPECT_TRUE(config.profiles[1].account_id.empty());
  EXPECT_TRUE(HasWarningContaining(config, "invalid role_arn"));
  EXPECT_TRUE(HasWarningContaining(config, "source_profile 'ghost'"));
}

TEST(AwsConfigParserTest, EmptyInput) {
  AwsConfig config = ParseAwsConfig("");
  EXPECT_TRUE(config.profiles.empty());
  EXPECT_TRUE(config.sso_sessions.empty());
  EXPECT_TRUE(config.warnings.empty());
}

}  // namespace
}  // namespace bhahma::aws
