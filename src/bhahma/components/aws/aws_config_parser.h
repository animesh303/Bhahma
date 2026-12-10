// Copyright 2026 The Bhahma Authors.
//
// Parser for the AWS CLI shared config file (~/.aws/config) (CONT-R2).
// Pure C++20, no I/O: callers read the file and pass its contents.

#ifndef BHAHMA_COMPONENTS_AWS_AWS_CONFIG_PARSER_H_
#define BHAHMA_COMPONENTS_AWS_AWS_CONFIG_PARSER_H_

#include <string>
#include <string_view>
#include <vector>

#include "bhahma/components/aws/aws_profile.h"

namespace bhahma::aws {

struct AwsConfig {
  std::vector<AwsProfile> profiles;          // In file order.
  std::vector<AwsSsoSession> sso_sessions;   // In file order.
  std::vector<std::string> warnings;         // Human-readable, with line numbers.

  // Returns nullptr if there is no profile called `name`.
  const AwsProfile* FindProfile(std::string_view name) const;
};

// Parses the contents of an AWS CLI config file, following the CLI's rules:
//   - Sections: [default], [profile NAME], [sso-session NAME]. Other sections
//     ([services ...], or a bare [NAME], which the CLI ignores in this file)
//     are skipped.
//   - "key = value" or "key: value"; keys are case-insensitive; whitespace
//     around keys and values is trimmed. No inline comments ("#" inside a value
//     is part of the value, as in the CLI).
//   - Whole-line comments start with '#' or ';'.
//   - Indented lines after a key are nested sub-values (e.g. "s3 =" blocks) and
//     are ignored.
//   - A section that appears twice is merged; later values win.
// Malformed input never fails the whole parse: bad lines are skipped and
// reported in `warnings`.
AwsConfig ParseAwsConfig(std::string_view contents);

}  // namespace bhahma::aws

#endif  // BHAHMA_COMPONENTS_AWS_AWS_CONFIG_PARSER_H_
