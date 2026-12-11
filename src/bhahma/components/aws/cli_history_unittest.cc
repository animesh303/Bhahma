// Copyright 2026 The Bhahma Authors.
//
// PANEL-T3 / PANEL-T4 proof: bhahma_unittests
// --gtest_filter=CliTokenizer*:CliHistoryRedaction*:CliVersion*

#include "bhahma/components/aws/cli_history.h"

#include <algorithm>
#include <string>
#include <vector>

#include "bhahma/components/aws/cli_args.h"
#include "bhahma/components/aws/cli_version.h"
#include "testing/gtest/include/gtest/gtest.h"

namespace bhahma::aws {
namespace {

using Args = std::vector<std::string>;

// FormatCliCommand() output tokenizes back to the same argv, so a history
// entry can be re-run as typed.
TEST(CliTokenizerTest, FormatRoundTrips) {
  constexpr char kBackslash[] = R"(C:\tmp\a b)";
  constexpr char kBoth[] = R"(it's "x" \ y)";
  const std::vector<Args> cases = {
      {"s3", "ls"},
      {"s3", "cp", "a b.txt", "s3://bucket/key with space"},
      {"logs", "filter-log-events", "--filter-pattern", "\"ERROR\""},
      {"ec2", "describe-instances", "--query", "Reservations[].Instances[]"},
      {"x", ""},
      {"x", kBackslash},
      {"x", kBoth},
      {"x", "tab\there"},
  };
  for (const Args& args : cases) {
    const std::string line = FormatCliCommand(args);
    EXPECT_EQ(ParseAwsCommand(line), args) << line;
  }
  EXPECT_EQ(FormatCliCommand({"s3", "ls"}), "aws s3 ls");
  EXPECT_EQ(FormatCliCommand({"s3", "ls", "a b"}), "aws s3 ls 'a b'");
}

TEST(CliHistoryRedactionTest, StoresRedactedEntries) {
  std::vector<std::string> history;
  AddToCliHistory(history, {"secretsmanager", "create-secret", "--name", "db",
                            "--secret-string", "hunter2"});
  AddToCliHistory(history,
                  {"configure", "set", "aws_secret_access_key", "abc/def"});
  AddToCliHistory(history, {"sts", "get-caller-identity", "--debug",
                            "AKIAABCDEFGHIJKLMNOP"});
  ASSERT_EQ(history.size(), 3u);
  // Most recent first.
  EXPECT_EQ(history[0], "aws sts get-caller-identity --debug <redacted>");
  EXPECT_EQ(history[1], "aws configure set aws_secret_access_key <redacted>");
  EXPECT_EQ(history[2],
            "aws secretsmanager create-secret --name db --secret-string "
            "<redacted>");
  for (const std::string& entry : history) {
    EXPECT_EQ(entry.find("hunter2"), std::string::npos);
    EXPECT_EQ(entry.find("abc/def"), std::string::npos);
    EXPECT_EQ(entry.find("AKIA"), std::string::npos);
  }
}

TEST(CliHistoryRedactionTest, MovesRepeatsToFrontAndCapsAtFifty) {
  std::vector<std::string> history;
  for (int i = 0; i < 60; ++i) {
    AddToCliHistory(history, {"echo", std::to_string(i)});
  }
  ASSERT_EQ(history.size(), kMaxCliHistory);
  EXPECT_EQ(history.front(), "aws echo 59");
  EXPECT_EQ(history.back(), "aws echo 10");

  AddToCliHistory(history, {"echo", "30"});
  EXPECT_EQ(history.size(), kMaxCliHistory);
  EXPECT_EQ(history.front(), "aws echo 30");
  EXPECT_EQ(std::count(history.begin(), history.end(), "aws echo 30"), 1);
}

TEST(CliVersionTest, ParsesVersionLines) {
  auto v2 = ParseCliVersion(
      "aws-cli/2.17.3 Python/3.11.9 Windows/10 exe/AMD64 prompt/off\r\n");
  ASSERT_TRUE(v2);
  EXPECT_EQ(v2->major, 2);
  EXPECT_EQ(v2->minor, 17);
  EXPECT_EQ(v2->patch, 3);
  EXPECT_EQ(v2->text, "2.17.3");
  EXPECT_TRUE(IsSupportedCliVersion(*v2));

  auto v1 = ParseCliVersion("aws-cli/1.29.0 Python/3.8.0 Windows/10 botocore/1.31.0");
  ASSERT_TRUE(v1);
  EXPECT_EQ(v1->major, 1);
  EXPECT_FALSE(IsSupportedCliVersion(*v1));

  auto short_form = ParseCliVersion("aws-cli/3 x");
  ASSERT_TRUE(short_form);
  EXPECT_EQ(short_form->major, 3);
  EXPECT_EQ(short_form->text, "3");

  EXPECT_FALSE(ParseCliVersion(""));
  EXPECT_FALSE(ParseCliVersion("command not found"));
  EXPECT_FALSE(ParseCliVersion("aws-cli/x.y"));
}

}  // namespace
}  // namespace bhahma::aws
