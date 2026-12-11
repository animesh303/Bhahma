// Copyright 2026 The Bhahma Authors.
//
// Reads the AWS CLI version from `aws --version` (PANEL-R5). Pure C++20, no
// //base.

#ifndef BHAHMA_COMPONENTS_AWS_CLI_VERSION_H_
#define BHAHMA_COMPONENTS_AWS_CLI_VERSION_H_

#include <optional>
#include <string>
#include <string_view>

namespace bhahma::aws {

struct CliVersion {
  int major = 0;
  int minor = 0;
  int patch = 0;
  // "2.17.3", as printed.
  std::string text;
};

// Finds "aws-cli/<major>[.<minor>[.<patch>]]" in the output of `aws --version`
// (CLI v2 prints it to stdout, v1 to stderr, so pass both). Nullopt if absent.
std::optional<CliVersion> ParseCliVersion(std::string_view output);

// AWS CLI v2 or later (PANEL-R5).
inline bool IsSupportedCliVersion(const CliVersion& version) {
  return version.major >= 2;
}

}  // namespace bhahma::aws

#endif  // BHAHMA_COMPONENTS_AWS_CLI_VERSION_H_
