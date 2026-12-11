// Copyright 2026 The Bhahma Authors.
//
// PAL-T3 proof: bhahma_unittests --gtest_filter=ServiceCatalog*

#include "bhahma/components/aws/service_catalog.h"

#include <set>
#include <string>

#include "testing/gtest/include/gtest/gtest.h"

namespace bhahma::aws {
namespace {

// PAL-R3 AC1: the bundled catalog parses and has at least 150 services.
TEST(ServiceCatalogTest, BundledCatalogHasAtLeast150Services) {
  EXPECT_GE(ServiceCatalog::Get().services().size(), 150u);
}

// PAL-R3 AC1: the short names engineers type resolve to the right service.
TEST(ServiceCatalogTest, CommonAliasesResolve) {
  const ServiceCatalog& catalog = ServiceCatalog::Get();
  const struct {
    const char* query;
    const char* id;
  } kCases[] = {
      {"ec2", "ec2"},           {"lambda", "lambda"},
      {"cw", "cloudwatch"},     {"logs", "logs"},
      {"ddb", "dynamodb"},      {"sm", "secretsmanager"},
      {"cfn", "cloudformation"}, {"k8s", "eks"},
      {"sfn", "stepfunctions"}, {"r53", "route53"},
  };
  for (const auto& c : kCases) {
    SCOPED_TRACE(c.query);
    const AwsService* service = catalog.Find(c.query);
    ASSERT_TRUE(service);
    EXPECT_EQ(service->id, c.id);
  }
}

TEST(ServiceCatalogTest, FindIgnoresCaseAndSpacesAndAcceptsNames) {
  const ServiceCatalog& catalog = ServiceCatalog::Get();
  ASSERT_TRUE(catalog.Find("  DDB "));
  EXPECT_EQ(catalog.Find("  DDB ")->id, "dynamodb");
  ASSERT_TRUE(catalog.Find("Secrets Manager"));
  EXPECT_EQ(catalog.Find("Secrets Manager")->id, "secretsmanager");
  EXPECT_FALSE(catalog.Find("no-such-service"));
  EXPECT_FALSE(catalog.Find(""));
}

TEST(ServiceCatalogTest, BundledEntriesAreWellFormed) {
  std::set<std::string> ids;
  for (const AwsService& service : ServiceCatalog::Get().services()) {
    SCOPED_TRACE(service.id);
    EXPECT_TRUE(ids.insert(service.id).second);
    EXPECT_FALSE(service.name.empty());
    ASSERT_FALSE(service.path.empty());
    EXPECT_EQ(service.path.front(), '/');
    // Regional services need the region in the path, or the console falls
    // back to the user's last region.
    if (!service.global) {
      EXPECT_NE(service.path.find("{region}"), std::string::npos);
    }
  }
}

TEST(ServiceCatalogTest, ConsoleUrlForRegionalService) {
  const AwsService* lambda = ServiceCatalog::Get().Find("lambda");
  ASSERT_TRUE(lambda);
  EXPECT_EQ(ServiceCatalog::ConsoleUrl(*lambda, "eu-west-1"),
            "https://eu-west-1.console.aws.amazon.com/lambda/home?region="
            "eu-west-1#/functions");
  EXPECT_EQ(ServiceCatalog::ConsoleUrl(*lambda, ""),
            "https://us-east-1.console.aws.amazon.com/lambda/home?region="
            "us-east-1#/functions");
}

TEST(ServiceCatalogTest, ConsoleUrlForGlobalService) {
  const AwsService* iam = ServiceCatalog::Get().Find("iam");
  ASSERT_TRUE(iam);
  EXPECT_EQ(ServiceCatalog::ConsoleUrl(*iam, "eu-west-1"),
            "https://console.aws.amazon.com/iam/home#/home");
}

TEST(ServiceCatalogTest, ConsoleUrlRejectsNonRegionText) {
  const AwsService* ec2 = ServiceCatalog::Get().Find("ec2");
  ASSERT_TRUE(ec2);
  const std::string url = ServiceCatalog::ConsoleUrl(*ec2, "evil.example/x");
  EXPECT_EQ(url.rfind("https://us-east-1.console.aws.amazon.com/", 0), 0u)
      << url;
  EXPECT_EQ(url.find("evil"), std::string::npos);
}

TEST(ServiceCatalogTest, ParseAcceptsMinimalCatalog) {
  std::optional<ServiceCatalog> catalog = ServiceCatalog::Parse(
      R"([{"id":"X","name":"X Service","path":"/x"},
          {"id":"y","name":"Y","aliases":["why"],"path":"/y","global":true}])");
  ASSERT_TRUE(catalog);
  ASSERT_EQ(catalog->services().size(), 2u);
  EXPECT_EQ(catalog->services()[0].id, "x");  // Lower-cased.
  EXPECT_FALSE(catalog->services()[0].global);
  EXPECT_TRUE(catalog->services()[1].global);
  ASSERT_TRUE(catalog->Find("why"));
  EXPECT_EQ(catalog->Find("why")->id, "y");
  EXPECT_TRUE(ServiceCatalog::Parse("[]"));
}

TEST(ServiceCatalogTest, ParseRejectsBadData) {
  const char* kBad[] = {
      "",
      "{}",
      "[",
      R"([{"id":"x","name":"X"}])",                         // No path.
      R"([{"id":"x","name":"X","path":"x"}])",              // Relative path.
      R"([{"id":"x","name":"X","path":"/x","typo":"1"}])",  // Unknown key.
      R"([{"id":"x","name":"X","path":"/x","global":1}])",  // Not a bool.
      R"([{"id":"x","name":"X","path":"/x"},)"
      R"({"id":"x","name":"X2","path":"/x2"}])",            // Duplicate id.
      R"([{"id":"x","name":"X","aliases":["y"],"path":"/x"},)"
      R"({"id":"y","name":"Y","path":"/y"}])",              // Alias = id.
      R"([{"id":"x","name":"X","path":"/x"}] trailing)",
      R"([{"id":"x","name":"X\q","path":"/x"}])",           // Bad escape.
  };
  for (const char* json : kBad) {
    SCOPED_TRACE(json);
    EXPECT_FALSE(ServiceCatalog::Parse(json));
  }
}

}  // namespace
}  // namespace bhahma::aws
