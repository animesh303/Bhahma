// Copyright 2026 The Bhahma Authors.
//
// PAL-T2 proof: bhahma_unittests --gtest_filter=ArnConsoleUrl*

#include "bhahma/components/aws/arn_console_url.h"

#include <set>
#include <string>

#include "testing/gtest/include/gtest/gtest.h"

namespace bhahma::aws {
namespace {

struct ConsoleCase {
  const char* arn;
  const char* url;
  bool deep_link;
};

// PAL-R2 AC1: one row per mapping. Expected URLs are written out in full.
constexpr ConsoleCase kCases[] = {
    // --- EC2 / VPC
    {"arn:aws:ec2:us-east-1:123456789012:instance/i-0abc",
     "https://us-east-1.console.aws.amazon.com/ec2/home?region=us-east-1"
     "#InstanceDetails:instanceId=i-0abc",
     true},
    {"arn:aws:ec2:us-east-1:123456789012:volume/vol-1",
     "https://us-east-1.console.aws.amazon.com/ec2/home?region=us-east-1"
     "#VolumeDetails:volumeId=vol-1",
     true},
    {"arn:aws:ec2:us-east-1:123456789012:security-group/sg-1",
     "https://us-east-1.console.aws.amazon.com/ec2/home?region=us-east-1"
     "#SecurityGroup:groupId=sg-1",
     true},
    {"arn:aws:ec2:us-east-1:123456789012:vpc/vpc-1",
     "https://us-east-1.console.aws.amazon.com/vpcconsole/home"
     "?region=us-east-1#VpcDetails:VpcId=vpc-1",
     true},
    {"arn:aws:ec2:us-east-1:123456789012:subnet/subnet-1",
     "https://us-east-1.console.aws.amazon.com/vpcconsole/home"
     "?region=us-east-1#SubnetDetails:subnetId=subnet-1",
     true},
    // --- S3
    {"arn:aws:s3:::my-bucket",
     "https://s3.console.aws.amazon.com/s3/buckets/my-bucket", true},
    {"arn:aws:s3:::my-bucket/logs/2026/app.log",
     "https://s3.console.aws.amazon.com/s3/object/my-bucket"
     "?prefix=logs%2F2026%2Fapp.log",
     true},
    // --- Lambda
    {"arn:aws:lambda:eu-west-1:123456789012:function:orders-api",
     "https://eu-west-1.console.aws.amazon.com/lambda/home?region=eu-west-1"
     "#/functions/orders-api",
     true},
    {"arn:aws:lambda:eu-west-1:123456789012:function:orders-api:prod",
     "https://eu-west-1.console.aws.amazon.com/lambda/home?region=eu-west-1"
     "#/functions/orders-api/aliases/prod",
     true},
    {"arn:aws:lambda:eu-west-1:123456789012:function:orders-api:7",
     "https://eu-west-1.console.aws.amazon.com/lambda/home?region=eu-west-1"
     "#/functions/orders-api/versions/7",
     true},
    {"arn:aws:lambda:eu-west-1:123456789012:function:orders-api:$LATEST",
     "https://eu-west-1.console.aws.amazon.com/lambda/home?region=eu-west-1"
     "#/functions/orders-api",
     true},
    // --- IAM (global)
    {"arn:aws:iam::123456789012:role/service-role/OrdersRole",
     "https://console.aws.amazon.com/iam/home#/roles/details/OrdersRole", true},
    {"arn:aws:iam::123456789012:user/division/Bob",
     "https://console.aws.amazon.com/iam/home#/users/details/Bob", true},
    {"arn:aws:iam::aws:policy/AdministratorAccess",
     "https://console.aws.amazon.com/iam/home#/policies/details/"
     "arn%3Aaws%3Aiam%3A%3Aaws%3Apolicy%2FAdministratorAccess",
     true},
    // --- RDS
    {"arn:aws:rds:us-east-1:123456789012:db:orders-db",
     "https://us-east-1.console.aws.amazon.com/rds/home?region=us-east-1"
     "#database:id=orders-db;is-cluster=false",
     true},
    {"arn:aws:rds:us-east-1:123456789012:cluster:orders-cluster",
     "https://us-east-1.console.aws.amazon.com/rds/home?region=us-east-1"
     "#database:id=orders-cluster;is-cluster=true",
     true},
    // --- DynamoDB (stream/index ARNs open the table)
    {"arn:aws:dynamodb:us-east-1:123456789012:table/Orders/stream/"
     "2026-01-01T00:00:00.000",
     "https://us-east-1.console.aws.amazon.com/dynamodbv2/home"
     "?region=us-east-1#table?name=Orders",
     true},
    // --- CloudWatch Logs (double-encoded names)
    {"arn:aws:logs:us-west-2:123456789012:log-group:/aws/lambda/orders:*",
     "https://us-west-2.console.aws.amazon.com/cloudwatch/home"
     "?region=us-west-2#logsV2:log-groups/log-group/"
     "$252Faws$252Flambda$252Forders",
     true},
    {"arn:aws:logs:us-west-2:123456789012:log-group:/app:log-stream:"
     "2026/12/10/[$LATEST]abc",
     "https://us-west-2.console.aws.amazon.com/cloudwatch/home"
     "?region=us-west-2#logsV2:log-groups/log-group/$252Fapp/log-events/"
     "2026$252F12$252F10$252F$255B$2524LATEST$255Dabc",
     true},
    // --- ECS
    {"arn:aws:ecs:us-east-1:123456789012:cluster/prod",
     "https://us-east-1.console.aws.amazon.com/ecs/v2/clusters/prod/services"
     "?region=us-east-1",
     true},
    {"arn:aws:ecs:us-east-1:123456789012:service/prod/api",
     "https://us-east-1.console.aws.amazon.com/ecs/v2/clusters/prod/services/"
     "api/health?region=us-east-1",
     true},
    {"arn:aws:ecs:us-east-1:123456789012:task/prod/0123abcd",
     "https://us-east-1.console.aws.amazon.com/ecs/v2/clusters/prod/tasks/"
     "0123abcd/configuration?region=us-east-1",
     true},
    // --- EKS
    {"arn:aws:eks:us-east-1:123456789012:cluster/prod",
     "https://us-east-1.console.aws.amazon.com/eks/home?region=us-east-1"
     "#/clusters/prod",
     true},
    // --- SQS / SNS
    {"arn:aws:sqs:ap-south-1:123456789012:orders",
     "https://ap-south-1.console.aws.amazon.com/sqs/v3/home?region=ap-south-1"
     "#/queues/https%3A%2F%2Fsqs.ap-south-1.amazonaws.com%2F123456789012"
     "%2Forders",
     true},
    {"arn:aws:sns:us-east-1:123456789012:alerts",
     "https://us-east-1.console.aws.amazon.com/sns/v3/home?region=us-east-1"
     "#/topic/arn:aws:sns:us-east-1:123456789012:alerts",
     true},
    {"arn:aws:sns:us-east-1:123456789012:alerts:"
     "8a21d249-4329-4871-acc6-7be709c6ea7f",
     "https://us-east-1.console.aws.amazon.com/sns/v3/home?region=us-east-1"
     "#/subscription/arn:aws:sns:us-east-1:123456789012:alerts:"
     "8a21d249-4329-4871-acc6-7be709c6ea7f",
     true},
    // --- CloudFormation
    {"arn:aws:cloudformation:us-east-1:123456789012:stack/web/1a2b",
     "https://us-east-1.console.aws.amazon.com/cloudformation/home"
     "?region=us-east-1#/stacks/stackinfo?stackId="
     "arn%3Aaws%3Acloudformation%3Aus-east-1%3A123456789012%3Astack%2Fweb"
     "%2F1a2b",
     true},
    // --- KMS
    {"arn:aws:kms:us-east-1:123456789012:key/"
     "1234abcd-12ab-34cd-56ef-1234567890ab",
     "https://us-east-1.console.aws.amazon.com/kms/home?region=us-east-1"
     "#/kms/keys/1234abcd-12ab-34cd-56ef-1234567890ab",
     true},
    // --- Secrets Manager (random 6-char suffix stripped)
    {"arn:aws:secretsmanager:us-east-1:123456789012:secret:"
     "prod/db-password-AbC123",
     "https://us-east-1.console.aws.amazon.com/secretsmanager/secret"
     "?name=prod%2Fdb-password&region=us-east-1",
     true},
    // --- Step Functions
    {"arn:aws:states:us-east-1:123456789012:stateMachine:OrderFlow",
     "https://us-east-1.console.aws.amazon.com/states/home?region=us-east-1"
     "#/statemachines/view/"
     "arn%3Aaws%3Astates%3Aus-east-1%3A123456789012%3AstateMachine"
     "%3AOrderFlow",
     true},
    {"arn:aws:states:us-east-1:123456789012:execution:OrderFlow:run-42",
     "https://us-east-1.console.aws.amazon.com/states/home?region=us-east-1"
     "#/v2/executions/details/"
     "arn%3Aaws%3Astates%3Aus-east-1%3A123456789012%3Aexecution"
     "%3AOrderFlow%3Arun-42",
     true},
    // --- Other partitions
    {"arn:aws-us-gov:lambda:us-gov-west-1:123456789012:function:fn",
     "https://console.amazonaws-us-gov.com/lambda/home?region=us-gov-west-1"
     "#/functions/fn",
     true},
    {"arn:aws-cn:s3:::cn-bucket",
     "https://console.amazonaws.cn/s3/buckets/cn-bucket", true},
    {"arn:aws-cn:iam::123456789012:role/R",
     "https://console.amazonaws.cn/iam/home#/roles/details/R", true},
    // --- PAL-R2 AC2: fallbacks to the service console home
    {"arn:aws:glue:us-east-1:123456789012:database/sales",
     "https://us-east-1.console.aws.amazon.com/glue/home?region=us-east-1",
     false},
    {"arn:aws:elasticloadbalancing:us-east-1:123456789012:loadbalancer/app/"
     "web/50dc",
     "https://us-east-1.console.aws.amazon.com/ec2/home?region=us-east-1",
     false},
    {"arn:aws:route53:::hostedzone/Z123",
     "https://console.aws.amazon.com/route53/home", false},
    {"arn:aws:ec2:us-east-1:123456789012:image/ami-1",
     "https://us-east-1.console.aws.amazon.com/ec2/home?region=us-east-1",
     false},
    {"arn:aws:kms:us-east-1:123456789012:alias/app",
     "https://us-east-1.console.aws.amazon.com/kms/home?region=us-east-1",
     false},
    {"arn:aws:ecs:us-east-1:123456789012:service/legacy-short-format",
     "https://us-east-1.console.aws.amazon.com/ecs/home?region=us-east-1",
     false},
};

TEST(ArnConsoleUrlTest, MapsArnsToConsoleUrls) {
  for (const ConsoleCase& c : kCases) {
    SCOPED_TRACE(c.arn);
    std::optional<Arn> arn = ParseArn(c.arn);
    ASSERT_TRUE(arn.has_value());
    ConsoleLink link = ConsoleLinkForArn(*arn);
    EXPECT_EQ(c.url, link.url);
    EXPECT_EQ(c.deep_link, link.deep_link);
  }
}

// PAL-R2 AC1: every service the requirement lists has at least one deep link.
TEST(ArnConsoleUrlTest, CoversEveryRequiredService) {
  const std::set<std::string> required = {
      "ec2",  "s3",  "lambda", "iam", "rds",            "dynamodb",
      "logs", "ecs", "eks",    "sqs", "sns",            "cloudformation",
      "kms",  "secretsmanager", "states"};
  std::set<std::string> covered;
  for (const ConsoleCase& c : kCases) {
    std::optional<Arn> arn = ParseArn(c.arn);
    ASSERT_TRUE(arn.has_value()) << c.arn;
    if (c.deep_link) {
      covered.insert(arn->service);
    }
  }
  for (const std::string& service : required) {
    EXPECT_TRUE(covered.count(service)) << "no deep-link case for " << service;
  }
}

TEST(ArnConsoleUrlTest, EveryUrlIsHttps) {
  for (const ConsoleCase& c : kCases) {
    std::optional<Arn> arn = ParseArn(c.arn);
    ASSERT_TRUE(arn.has_value()) << c.arn;
    EXPECT_EQ(0u, ConsoleLinkForArn(*arn).url.rfind("https://", 0)) << c.arn;
  }
}

TEST(ArnConsoleUrlTest, PercentEncode) {
  EXPECT_EQ("", PercentEncode(""));
  EXPECT_EQ("AZaz09-_.~", PercentEncode("AZaz09-_.~"));
  EXPECT_EQ("a%20b%2Fc%3A%3F%23%26%3D%25", PercentEncode("a b/c:?#&=%"));
  EXPECT_EQ("%C3%A9", PercentEncode("\xC3\xA9"));  // UTF-8 bytes.
}

}  // namespace
}  // namespace bhahma::aws
