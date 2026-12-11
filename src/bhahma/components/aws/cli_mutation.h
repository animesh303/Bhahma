// Copyright 2026 The Bhahma Authors.
//
// Detects AWS CLI commands that change resources (GUARD-R4), so the CLI runner
// can ask for confirmation before running one against a prod profile. Pure
// C++20, no //base.

#ifndef BHAHMA_COMPONENTS_AWS_CLI_MUTATION_H_
#define BHAHMA_COMPONENTS_AWS_CLI_MUTATION_H_

#include <string>
#include <string_view>
#include <vector>

namespace bhahma::aws {

// The service and operation of an AWS CLI command line, e.g. "ec2" and
// "terminate-instances". Either is empty if the command line has none.
struct CliCommand {
  std::string service;
  std::string operation;
};

// Finds the service and operation in `argv`. A leading "aws" is optional and
// global options (--profile x, --region=x, --debug...) may come first.
CliCommand ParseCliCommand(const std::vector<std::string>& argv);

// True if running `argv` may change or delete resources:
//   - an operation whose first word is one of delete, terminate, put, update,
//     remove, create, modify, stop, reboot, detach, disassociate, revoke,
//     purge, deploy or execute (e.g. "delete-stack", "execute-change-set");
//   - s3 rm, s3 mv, s3 rb, or s3 sync with --delete.
// Asking for help ("... help") is never mutating.
bool IsMutating(const std::vector<std::string>& argv);

}  // namespace bhahma::aws

#endif  // BHAHMA_COMPONENTS_AWS_CLI_MUTATION_H_
