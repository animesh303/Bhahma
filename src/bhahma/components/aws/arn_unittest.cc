// Copyright 2026 The Bhahma Authors.
//
// PAL-T1 proof: bhahma_unittests --gtest_filter=ArnParser*

#include "bhahma/components/aws/arn.h"

#include <string>
#include <vector>

#include "testing/gtest/include/gtest/gtest.h"

namespace bhahma::aws {
namespace {

struct ValidCase {
  const char* input;
  Arn expected;
};

// One row per resource shape named in PAL-R1 AC1, plus the services in PAL-R2.
std::vector<ValidCase> ValidCases() {
  return {
    // type/id
    {"arn:aws:ec2:us-east-1:123456789012:instance/i-0abc123def4567890",
     {"aws", "ec2", "us-east-1", "123456789012",
      "instance/i-0abc123def4567890", "instance", "i-0abc123def4567890"}},
    // type:id with extra colons (qualifier) kept in the id
    {"arn:aws:lambda:eu-west-1:123456789012:function:orders-api:prod",
     {"aws", "lambda", "eu-west-1", "123456789012",
      "function:orders-api:prod", "function", "orders-api:prod"}},
    // log group: colon type, slashes and trailing ":*" in the id
    {"arn:aws:logs:us-west-2:123456789012:log-group:/aws/lambda/orders:*",
     {"aws", "logs", "us-west-2", "123456789012",
      "log-group:/aws/lambda/orders:*", "log-group", "/aws/lambda/orders:*"}},
    // IAM: empty region, path in the id
    {"arn:aws:iam::123456789012:role/service-role/OrdersLambdaRole",
     {"aws", "iam", "", "123456789012", "role/service-role/OrdersLambdaRole",
      "role", "service-role/OrdersLambdaRole"}},
    // AWS-managed policy: account "aws"
    {"arn:aws:iam::aws:policy/AdministratorAccess",
     {"aws", "iam", "", "aws", "policy/AdministratorAccess", "policy",
      "AdministratorAccess"}},
    // S3 bucket: empty region and account
    {"arn:aws:s3:::my-bucket",
     {"aws", "s3", "", "", "my-bucket", "bucket", "my-bucket"}},
    // S3 object: key with slashes
    {"arn:aws:s3:::my-bucket/logs/2026/12/10/app.log",
     {"aws", "s3", "", "", "my-bucket/logs/2026/12/10/app.log", "object",
      "my-bucket/logs/2026/12/10/app.log"}},
    // Plain id, untyped service
    {"arn:aws:sqs:ap-south-1:123456789012:orders-queue",
     {"aws", "sqs", "ap-south-1", "123456789012", "orders-queue", "",
      "orders-queue"}},
    // SNS subscription: name:uuid stays untyped
    {"arn:aws:sns:us-east-1:123456789012:alerts:"
     "8a21d249-4329-4871-acc6-7be709c6ea7f",
     {"aws", "sns", "us-east-1", "123456789012",
      "alerts:8a21d249-4329-4871-acc6-7be709c6ea7f", "",
      "alerts:8a21d249-4329-4871-acc6-7be709c6ea7f"}},
    {"arn:aws:dynamodb:us-east-1:123456789012:table/Orders",
     {"aws", "dynamodb", "us-east-1", "123456789012", "table/Orders", "table",
      "Orders"}},
    {"arn:aws:states:us-east-1:123456789012:execution:OrderFlow:run-42",
     {"aws", "states", "us-east-1", "123456789012",
      "execution:OrderFlow:run-42", "execution", "OrderFlow:run-42"}},
    {"arn:aws:kms:us-east-1:123456789012:key/1234abcd-12ab-34cd-56ef-"
     "1234567890ab",
     {"aws", "kms", "us-east-1", "123456789012",
      "key/1234abcd-12ab-34cd-56ef-1234567890ab", "key",
      "1234abcd-12ab-34cd-56ef-1234567890ab"}},
    // Other partitions
    {"arn:aws-us-gov:ec2:us-gov-west-1:123456789012:vpc/vpc-0123",
     {"aws-us-gov", "ec2", "us-gov-west-1", "123456789012", "vpc/vpc-0123",
      "vpc", "vpc-0123"}},
    {"arn:aws-cn:s3:::cn-bucket",
     {"aws-cn", "s3", "", "", "cn-bucket", "bucket", "cn-bucket"}},
    // Surrounding whitespace (pasted text) is ignored
    {"  arn:aws:eks:us-east-1:123456789012:cluster/prod\n",
     {"aws", "eks", "us-east-1", "123456789012", "cluster/prod", "cluster",
      "prod"}},
  };
}

TEST(ArnParserTest, ParsesValidArns) {
  for (const ValidCase& c : ValidCases()) {
    SCOPED_TRACE(c.input);
    std::optional<Arn> arn = ParseArn(c.input);
    ASSERT_TRUE(arn.has_value());
    EXPECT_EQ(c.expected, *arn);
  }
}

TEST(ArnParserTest, RejectsInvalidInput) {
  const char* kInvalid[] = {
      "",
      "   ",
      "arn",
      "arn:aws",
      "arn:aws:s3",
      "arn:aws:s3::",
      "arn:aws:s3:::",                              // empty resource
      "ARN:aws:s3:::bucket",                        // prefix is case-sensitive
      "urn:aws:s3:::bucket",
      "arn:aws-iso:s3:::bucket",                    // unsupported partition
      "arn::s3:::bucket",                           // empty partition
      "arn:aws::us-east-1:123456789012:thing",      // empty service
      "arn:aws:EC2:us-east-1:123456789012:instance/i-1",  // uppercase service
      "arn:aws:ec2:US-EAST-1:123456789012:instance/i-1",  // uppercase region
      "arn:aws:ec2:us-east-1:12345:instance/i-1",          // short account
      "arn:aws:ec2:us-east-1:1234567890123:instance/i-1",  // long account
      "arn:aws:ec2:us-east-1:12345678901a:instance/i-1",   // non-digit
      "arn:aws:iam::123456789012:role/",            // type without id
      "arn:aws:iam::123456789012:/Name",            // id without type
      "arn:aws:s3:::/leading-slash",
      "arn:aws:ec2:us-east-1:123456789012:instance/i-1 extra",  // inner space
      "arn:aws:ec2:us-east-1:123456789012:instance/i-1\tx",     // inner tab
  };
  for (const char* input : kInvalid) {
    SCOPED_TRACE(input);
    EXPECT_FALSE(ParseArn(input).has_value());
  }
}

TEST(ArnParserTest, RejectsOverlongInput) {
  std::string arn = "arn:aws:s3:::bucket/" + std::string(3000, 'k');
  EXPECT_FALSE(ParseArn(arn).has_value());
}

TEST(ArnParserTest, KnownPartitions) {
  EXPECT_TRUE(IsKnownPartition("aws"));
  EXPECT_TRUE(IsKnownPartition("aws-cn"));
  EXPECT_TRUE(IsKnownPartition("aws-us-gov"));
  EXPECT_FALSE(IsKnownPartition("aws-iso"));
  EXPECT_FALSE(IsKnownPartition("AWS"));
  EXPECT_FALSE(IsKnownPartition(""));
}

}  // namespace
}  // namespace bhahma::aws
