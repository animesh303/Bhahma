// Copyright 2026 The Bhahma Authors.

#include "bhahma/browser/autocomplete/aws_suggestions.h"

#include "testing/gtest/include/gtest/gtest.h"
#include "url/gurl.h"

namespace bhahma::aws {
namespace {

TEST(AwsSuggestionsTest, Arn) {
  auto s = SuggestForArn(u" arn:aws:lambda:eu-west-1:111122223333:function:fn ");
  ASSERT_TRUE(s);
  EXPECT_TRUE(s->deep_link);
  EXPECT_EQ(s->account_id, "111122223333");
  EXPECT_EQ(s->url.host(), "eu-west-1.console.aws.amazon.com");
  EXPECT_FALSE(SuggestForArn(u"lambda my function"));
  EXPECT_FALSE(SuggestForArn(u"arn:nope"));
}

TEST(AwsSuggestionsTest, ServicesExactFirst) {
  auto results = SuggestServices(u"ec2", "", 5);
  ASSERT_FALSE(results.empty());
  EXPECT_EQ(results[0].service_id, "ec2");

  results = SuggestServices(u"lam", "eu-west-1", 5);
  ASSERT_FALSE(results.empty());
  EXPECT_EQ(results[0].service_id, "lambda");
  EXPECT_EQ(results[0].url.host(), "eu-west-1.console.aws.amazon.com");

  EXPECT_TRUE(SuggestServices(u"   ", "", 5).empty());
  EXPECT_LE(SuggestServices(u"s", "", 3).size(), 3u);
}

TEST(AwsSuggestionsTest, BadRegionUsesDefault) {
  auto results = SuggestServices(u"lambda", "evil.example.com/", 1);
  ASSERT_EQ(results.size(), 1u);
  EXPECT_EQ(results[0].url.host(), "us-east-1.console.aws.amazon.com");
}

TEST(AwsSuggestionsTest, RegionFromConsoleUrl) {
  EXPECT_EQ(RegionFromConsoleUrl(GURL(
                "https://eu-central-1.console.aws.amazon.com/ec2/home")),
            "eu-central-1");
  EXPECT_EQ(RegionFromConsoleUrl(GURL(
                "https://console.aws.amazon.com/lambda/home?region=ap-south-1")),
            "ap-south-1");
  EXPECT_EQ(RegionFromConsoleUrl(GURL("https://console.aws.amazon.com/iam/")),
            "");
  EXPECT_EQ(RegionFromConsoleUrl(
                GURL("https://eu-west-1.console.aws.amazon.com.evil.com/")),
            "");
  EXPECT_EQ(RegionFromConsoleUrl(GURL("http://eu-west-1.console.aws.amazon.com/")),
            "");
  EXPECT_TRUE(IsConsoleUrl(GURL("https://console.amazonaws.cn/")));
  EXPECT_FALSE(IsConsoleUrl(GURL("https://example.com/")));
}

}  // namespace
}  // namespace bhahma::aws

namespace bhahma::aws {
namespace {

TEST(AwsSuggestionsTest, WithConsoleRegion) {
  EXPECT_EQ(WithConsoleRegion(GURL("https://eu-west-1.console.aws.amazon.com/"
                                   "lambda/home?region=eu-west-1#/functions"),
                              "ap-south-1")
                .spec(),
            "https://ap-south-1.console.aws.amazon.com/lambda/home?region=ap-"
            "south-1#/functions");
  EXPECT_EQ(
      WithConsoleRegion(GURL("https://console.aws.amazon.com/ec2/home"),
                        "us-west-2")
          .spec(),
      "https://console.aws.amazon.com/ec2/home?region=us-west-2");
  EXPECT_FALSE(WithConsoleRegion(GURL("https://example.com/"), "us-west-2")
                   .is_valid());
  EXPECT_FALSE(WithConsoleRegion(
                   GURL("https://console.aws.amazon.com/"), "evil.com")
                   .is_valid());
  EXPECT_TRUE(FindAwsRegion("eu-central-1"));
  EXPECT_FALSE(FindAwsRegion("xx-nowhere-1"));
}

}  // namespace
}  // namespace bhahma::aws
