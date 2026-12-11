// Copyright 2026 The Bhahma Authors.
//
// GUARD-T4 proof (unit part, GUARD-R4 AC1):
// bhahma_unittests --gtest_filter=CliMutation*

#include "bhahma/components/aws/cli_mutation.h"

#include <sstream>
#include <string>
#include <vector>

#include "testing/gtest/include/gtest/gtest.h"

namespace bhahma::aws {
namespace {

std::vector<std::string> Split(const std::string& command) {
  std::istringstream in(command);
  std::vector<std::string> argv;
  for (std::string arg; in >> arg;) {
    argv.push_back(arg);
  }
  return argv;
}

TEST(CliMutationTest, ParsesServiceAndOperationPastGlobalOptions) {
  const struct {
    const char* command;
    const char* service;
    const char* operation;
  } kCases[] = {
      {"aws ec2 describe-instances", "ec2", "describe-instances"},
      {"ec2 describe-instances", "ec2", "describe-instances"},
      {"aws --profile prod --region eu-west-1 lambda list-functions", "lambda",
       "list-functions"},
      {"aws --region=eu-west-1 --debug s3 ls", "s3", "ls"},
      {"aws --output json --no-cli-pager sts get-caller-identity", "sts",
       "get-caller-identity"},
      {"AWS EC2 Terminate-Instances", "ec2", "terminate-instances"},
      {"aws s3", "s3", ""},
      {"aws", "", ""},
      {"", "", ""},
  };
  for (const auto& c : kCases) {
    SCOPED_TRACE(c.command);
    CliCommand command = ParseCliCommand(Split(c.command));
    EXPECT_EQ(command.service, c.service);
    EXPECT_EQ(command.operation, c.operation);
  }
}

// GUARD-R4 AC1: a table of commands -> mutating yes/no.
TEST(CliMutationTest, ClassifiesCommands) {
  const struct {
    const char* command;
    bool mutating;
  } kCases[] = {
      // Reads.
      {"aws ec2 describe-instances", false},
      {"aws s3 ls s3://bucket", false},
      {"aws logs tail /aws/lambda/fn --follow", false},
      {"aws sts get-caller-identity", false},
      {"aws ce get-cost-and-usage --time-period Start=a,End=b", false},
      {"aws dynamodb scan --table-name t", false},
      {"aws s3 cp s3://bucket/key .", false},
      {"aws s3 sync s3://bucket ./local", false},
      // Verb table.
      {"aws ec2 terminate-instances --instance-ids i-1", true},
      {"aws cloudformation delete-stack --stack-name s", true},
      {"aws s3api put-bucket-policy --bucket b --policy p", true},
      {"aws lambda update-function-code --function-name f", true},
      {"aws iam remove-role-from-instance-profile", true},
      {"aws ec2 create-vpc --cidr-block 10.0.0.0/16", true},
      {"aws rds modify-db-instance --db-instance-identifier d", true},
      {"aws ec2 stop-instances --instance-ids i-1", true},
      {"aws ec2 reboot-instances --instance-ids i-1", true},
      {"aws ec2 detach-volume --volume-id v", true},
      {"aws ec2 disassociate-address --association-id a", true},
      {"aws ec2 revoke-security-group-ingress --group-id g", true},
      {"aws sqs purge-queue --queue-url u", true},
      {"aws cloudformation deploy --template-file t --stack-name s", true},
      {"aws cloudformation execute-change-set --change-set-name c", true},
      {"aws --profile prod --region us-east-1 ec2 delete-vpc --vpc-id v", true},
      // s3 high-level commands.
      {"aws s3 rm s3://bucket/key", true},
      {"aws s3 rm s3://bucket --recursive", true},
      {"aws s3 mv s3://a/k s3://b/k", true},
      {"aws s3 rb s3://bucket --force", true},
      {"aws s3 sync . s3://bucket --delete", true},
      // Help never runs anything.
      {"aws ec2 terminate-instances help", false},
      {"aws ec2 help", false},
      // A verb only counts as the operation's first word.
      {"aws ec2 describe-stopped-things", false},
      {"aws configure list", false},
  };
  for (const auto& c : kCases) {
    SCOPED_TRACE(c.command);
    EXPECT_EQ(IsMutating(Split(c.command)), c.mutating);
  }
}

}  // namespace
}  // namespace bhahma::aws
