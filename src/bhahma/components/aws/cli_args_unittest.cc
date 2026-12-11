// Copyright 2026 The Bhahma Authors.
//
// PANEL-T4 proof: bhahma_unittests --gtest_filter=CliHistoryRedaction*
// (with CliInput* for PANEL-R2 AC1 and AC2).

#include "bhahma/components/aws/cli_args.h"

#include <string>
#include <vector>

#include "testing/gtest/include/gtest/gtest.h"

namespace bhahma::aws {
namespace {

using Args = std::vector<std::string>;

TEST(CliInputTest, TokenizesWithoutAShell) {
  EXPECT_EQ(TokenizeCliInput("  s3   ls  "), (Args{"s3", "ls"}));
  EXPECT_EQ(TokenizeCliInput("a 'b c' \"d e\""), (Args{"a", "b c", "d e"}));
  EXPECT_EQ(TokenizeCliInput("--query 'Reservations[].Instances[]'"),
            (Args{"--query", "Reservations[].Instances[]"}));
  // Raw literals live outside the macros: MSVC mis-parses them inside.
  constexpr char kEscapes[] = R"(x "say \"hi\" \\ \n")";
  constexpr char kEscapesOut[] = R"(say "hi" \ \n)";
  EXPECT_EQ(TokenizeCliInput(kEscapes), (Args{"x", kEscapesOut}));
  constexpr char kWindowsPath[] = R"(fileb://C:\tmp\a.zip)";
  EXPECT_EQ(TokenizeCliInput(kWindowsPath), (Args{kWindowsPath}));
  EXPECT_EQ(TokenizeCliInput("a'b'\"c\"d"), (Args{"abcd"}));
  EXPECT_EQ(TokenizeCliInput("''"), (Args{""}));
  EXPECT_EQ(TokenizeCliInput(""), (Args{}));
  // Shell syntax is just text: nothing is expanded, piped or chained.
  EXPECT_EQ(TokenizeCliInput("ls $HOME; rm -rf / | x && `y`"),
            (Args{"ls", "$HOME;", "rm", "-rf", "/", "|", "x", "&&", "`y`"}));
}

TEST(CliInputTest, RejectsUnterminatedQuotes) {
  EXPECT_FALSE(TokenizeCliInput("a 'b"));
  EXPECT_FALSE(TokenizeCliInput("a \"b"));
  EXPECT_FALSE(TokenizeCliInput("a \"b\\\""));
}

TEST(CliInputTest, OnlyAwsCommandsAreAccepted) {
  EXPECT_EQ(ParseAwsCommand("aws s3 ls"), (Args{"s3", "ls"}));
  EXPECT_EQ(ParseAwsCommand("AWS sts get-caller-identity"),
            (Args{"sts", "get-caller-identity"}));
  EXPECT_FALSE(ParseAwsCommand("aws"));
  EXPECT_FALSE(ParseAwsCommand(""));
  EXPECT_FALSE(ParseAwsCommand("s3 ls"));
  EXPECT_FALSE(ParseAwsCommand("powershell -c aws s3 ls"));
  EXPECT_FALSE(ParseAwsCommand("C:\\tools\\aws.exe s3 ls"));
  EXPECT_FALSE(ParseAwsCommand("aws.cmd s3 ls"));
  EXPECT_FALSE(ParseAwsCommand("aws 'unterminated"));
}

TEST(CliHistoryRedactionTest, RedactsSecretOptionValues) {
  EXPECT_EQ(RedactForHistory({"secretsmanager", "create-secret", "--name", "db",
                              "--secret-string", "hunter2"}),
            (Args{"secretsmanager", "create-secret", "--name", "db",
                  "--secret-string", "<redacted>"}));
  EXPECT_EQ(RedactForHistory({"x", "--SESSION-TOKEN", "abc", "--region",
                              "eu-west-1"}),
            (Args{"x", "--SESSION-TOKEN", "<redacted>", "--region",
                  "eu-west-1"}));
  EXPECT_EQ(RedactForHistory({"rds", "modify-db-instance",
                              "--master-user-password", "pw"}),
            (Args{"rds", "modify-db-instance", "--master-user-password",
                  "<redacted>"}));
  EXPECT_EQ(RedactForHistory({"x", "--password=pw", "--secret-binary=b"}),
            (Args{"x", "--password=<redacted>", "--secret-binary=<redacted>"}));
  EXPECT_EQ(RedactForHistory({"x", "--cli-input-json", "{\"Password\":\"p\"}"}),
            (Args{"x", "--cli-input-json", "<redacted>"}));
  EXPECT_EQ(RedactForHistory({"x", "--cli-input-yaml=file://in.yaml"}),
            (Args{"x", "--cli-input-yaml=<redacted>"}));
}

TEST(CliHistoryRedactionTest, SecretOptionFollowedByOptionIsAFlag) {
  EXPECT_EQ(RedactForHistory({"x", "--no-token", "--debug"}),
            (Args{"x", "--no-token", "--debug"}));
  EXPECT_EQ(RedactForHistory({"x", "--secret-string"}),
            (Args{"x", "--secret-string"}));
}

TEST(CliHistoryRedactionTest, RedactsConfigureSetSecrets) {
  EXPECT_EQ(RedactForHistory({"configure", "set", "aws_secret_access_key",
                              "wJalrXUtnFEMI/K7MDENG/bPxRfiCYEXAMPLEKEY"}),
            (Args{"configure", "set", "aws_secret_access_key", "<redacted>"}));
  EXPECT_EQ(RedactForHistory({"configure", "set", "aws_session_token", "t"}),
            (Args{"configure", "set", "aws_session_token", "<redacted>"}));
  EXPECT_EQ(RedactForHistory({"configure", "set", "region", "eu-west-1"}),
            (Args{"configure", "set", "region", "eu-west-1"}));
}

TEST(CliHistoryRedactionTest, RedactsAccessKeyIds) {
  EXPECT_EQ(RedactForHistory({"iam", "delete-access-key", "--access-key-id",
                              "AKIAIOSFODNN7EXAMPLE"}),
            (Args{"iam", "delete-access-key", "--access-key-id",
                  "<redacted>"}));
  EXPECT_EQ(RedactForHistory({"x", "key=ASIAIOSFODNN7EXAMPLE,next"}),
            (Args{"x", "key=<redacted>,next"}));
  // Too short, too long, or inside a longer word: not a key ID.
  EXPECT_EQ(RedactForHistory({"AKIAIOSFODNN7EXAMPL", "AKIAIOSFODNN7EXAMPLE1",
                              "XAKIAIOSFODNN7EXAMPLE"}),
            (Args{"AKIAIOSFODNN7EXAMPL", "AKIAIOSFODNN7EXAMPLE1",
                  "XAKIAIOSFODNN7EXAMPLE"}));
}

TEST(CliHistoryRedactionTest, LeavesOrdinaryCommandsAlone) {
  const Args args = {"ec2", "describe-instances", "--filters",
                     "Name=tag:env,Values=prod", "--query", "x"};
  EXPECT_EQ(RedactForHistory(args), args);
}

}  // namespace
}  // namespace bhahma::aws
