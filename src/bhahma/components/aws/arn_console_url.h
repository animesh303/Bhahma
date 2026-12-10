// Copyright 2026 The Bhahma Authors.
//
// ARN -> AWS console deep link (PAL-R2). Pure C++20, no //base: returns a URL
// string; browser code wraps it in a GURL.

#ifndef BHAHMA_COMPONENTS_AWS_ARN_CONSOLE_URL_H_
#define BHAHMA_COMPONENTS_AWS_ARN_CONSOLE_URL_H_

#include <string>
#include <string_view>

#include "bhahma/components/aws/arn.h"

namespace bhahma::aws {

struct ConsoleLink {
  std::string url;
  // True when `url` opens the resource itself; false when it falls back to the
  // service's console home (PAL-R2 AC2) because the resource type is not mapped.
  bool deep_link = false;

  bool operator==(const ConsoleLink&) const = default;
};

// Returns the console URL for `arn`. Always returns a non-empty https URL for a
// parsed Arn. Hosts follow the partition: console.aws.amazon.com (regional
// subdomain when the ARN has a region), console.amazonaws-us-gov.com,
// console.amazonaws.cn.
ConsoleLink ConsoleLinkForArn(const Arn& arn);

// Percent-encodes everything except RFC 3986 unreserved characters. Exposed
// for tests and for callers building console URLs from names.
std::string PercentEncode(std::string_view text);

}  // namespace bhahma::aws

#endif  // BHAHMA_COMPONENTS_AWS_ARN_CONSOLE_URL_H_
