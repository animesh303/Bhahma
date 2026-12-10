// Copyright 2026 The Bhahma Authors.
//
// ARN parsing (PAL-R1). Pure C++20, no //base dependency, so it can be unit-tested
// standalone and reused from browser, WebUI handlers and tools.

#ifndef BHAHMA_COMPONENTS_AWS_ARN_H_
#define BHAHMA_COMPONENTS_AWS_ARN_H_

#include <optional>
#include <string>
#include <string_view>

namespace bhahma::aws {

// A parsed Amazon Resource Name:
//   arn:<partition>:<service>:<region>:<account_id>:<resource>
//
// `resource` is always the full, unmodified resource part. It is also split into
// `resource_type` and `resource_id`:
//   - Typed resources ("role/path/Name", "function:fn:alias", "log-group:/a/b:*")
//     split at the first '/' or ':'  ->  type "role", id "path/Name".
//   - S3 bucket/object ARNs (empty region and account) get the synthetic type
//     "bucket" (no '/') or "object" (contains '/'); the id is the whole resource
//     ("my-bucket" or "my-bucket/path/key").
//   - Services whose resources have no type (sns, sqs) and resources with no
//     separator get an empty type; the id is the whole resource.
struct Arn {
  std::string partition;   // "aws", "aws-cn" or "aws-us-gov".
  std::string service;     // e.g. "lambda", "s3", "iam".
  std::string region;      // May be empty (IAM, S3, CloudFront...).
  std::string account_id;  // 12 digits, empty (S3), or "aws" (AWS-managed IAM policies).
  std::string resource;
  std::string resource_type;
  std::string resource_id;

  bool operator==(const Arn&) const = default;
};

// Returns true for partitions Bhahma supports: aws, aws-cn, aws-us-gov.
bool IsKnownPartition(std::string_view partition);

// Parses `text` (leading/trailing ASCII whitespace is ignored). Returns nullopt
// unless `text` is a well-formed ARN in a known partition. Never throws.
std::optional<Arn> ParseArn(std::string_view text);

}  // namespace bhahma::aws

#endif  // BHAHMA_COMPONENTS_AWS_ARN_H_
