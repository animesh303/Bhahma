// Copyright 2026 The Bhahma Authors.
//
// AWS suggestions shared by the omnibox provider (PAL-R4, PAL-R5) and the
// Ctrl+K palette provider (PAL-R6): ARN -> console link, service search, and
// the region of the console page the user is on.

#ifndef BHAHMA_BROWSER_AUTOCOMPLETE_AWS_SUGGESTIONS_H_
#define BHAHMA_BROWSER_AUTOCOMPLETE_AWS_SUGGESTIONS_H_

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "url/gurl.h"

namespace bhahma::aws {

struct ArnSuggestion {
  GURL url;
  std::u16string title;        // "Open lambda function my-fn in the AWS console".
  std::string account_id;      // For container routing (PAL-R4 AC2).
  bool deep_link = false;      // False: the service's console home.
};

// If `text` (trimmed) is an ARN, its console link.
std::optional<ArnSuggestion> SuggestForArn(std::u16string_view text);

struct ServiceSuggestion {
  std::string service_id;
  std::u16string name;
  GURL url;
  int score = 0;  // Higher is better; comparable within one query.
};

// Catalog services matching `query`, best first, at most `max_results`.
// An exact id or alias ("ec2", "fn") ranks first; then fuzzy matches on the
// name, id and aliases. URLs open in `region` (empty: the catalog default).
std::vector<ServiceSuggestion> SuggestServices(std::u16string_view query,
                                               std::string_view region,
                                               size_t max_results);

// The AWS region of a console URL: the "region" query parameter, else the
// "<region>.console.aws.amazon.com" host. Empty if neither.
std::string RegionFromConsoleUrl(const GURL& url);

// Whether `url` is an AWS console page (any partition).
bool IsConsoleUrl(const GURL& url);

struct AwsRegion {
  std::string_view id;    // "eu-west-1".
  std::string_view name;  // "Europe (Ireland)".
};

// The commercial regions, in the console's menu order.
const std::vector<AwsRegion>& GetAwsRegions();
const AwsRegion* FindAwsRegion(std::string_view id);

// `url` (a console page) switched to `region`: the "<region>." host label and
// the "region" query parameter are replaced, or the parameter added. Returns
// an empty GURL if `url` is not a console page or `region` is not listed.
GURL WithConsoleRegion(const GURL& url, std::string_view region);

}  // namespace bhahma::aws

#endif  // BHAHMA_BROWSER_AUTOCOMPLETE_AWS_SUGGESTIONS_H_
