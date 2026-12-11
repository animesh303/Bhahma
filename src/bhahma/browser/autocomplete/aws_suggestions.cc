// Copyright 2026 The Bhahma Authors.

#include "bhahma/browser/autocomplete/aws_suggestions.h"

#include <algorithm>

#include "base/no_destructor.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "bhahma/components/aws/arn.h"
#include "bhahma/components/aws/arn_console_url.h"
#include "bhahma/components/aws/service_catalog.h"
#include "bhahma/components/palette/fuzzy_match.h"
#include "net/base/url_util.h"

namespace bhahma::aws {
namespace {

constexpr std::string_view kConsoleHosts[] = {
    "console.aws.amazon.com", "console.amazonaws-us-gov.com",
    "console.amazonaws.cn"};

bool IsRegionName(std::string_view region) {
  return !region.empty() && region.size() <= 32 &&
         std::ranges::all_of(region, [](char c) {
           return base::IsAsciiLower(c) || base::IsAsciiDigit(c) || c == '-';
         });
}

// Above any fuzzy score.
constexpr int kExactScore = 1000000;

}  // namespace

std::optional<ArnSuggestion> SuggestForArn(std::u16string_view text) {
  const std::string trimmed(base::TrimWhitespaceASCII(
      base::UTF16ToUTF8(text), base::TRIM_ALL));
  if (!trimmed.starts_with("arn:")) {
    return std::nullopt;
  }
  std::optional<Arn> arn = ParseArn(trimmed);
  if (!arn) {
    return std::nullopt;
  }
  ConsoleLink link = ConsoleLinkForArn(*arn);
  GURL url(link.url);
  if (!url.is_valid() || !url.SchemeIs("https")) {
    return std::nullopt;
  }
  ArnSuggestion suggestion;
  suggestion.url = std::move(url);
  suggestion.deep_link = link.deep_link;
  suggestion.account_id = arn->account_id;
  std::string what = arn->service;
  if (!arn->resource_type.empty()) {
    what += " " + arn->resource_type;
  }
  if (!arn->resource_id.empty()) {
    what += " " + arn->resource_id;
  }
  suggestion.title = base::UTF8ToUTF16(
      link.deep_link ? "Open " + what + " in the AWS console"
                     : "Open " + arn->service + " in the AWS console");
  return suggestion;
}

std::vector<ServiceSuggestion> SuggestServices(std::u16string_view query,
                                               std::string_view region,
                                               size_t max_results) {
  const std::u16string q(
      base::TrimWhitespace(query, base::TRIM_ALL));
  std::vector<ServiceSuggestion> results;
  if (q.empty() || max_results == 0) {
    return results;
  }
  const ServiceCatalog& catalog = ServiceCatalog::Get();
  const std::string q8 = base::ToLowerASCII(base::UTF16ToUTF8(q));
  const AwsService* exact = catalog.Find(q8);

  for (const AwsService& service : catalog.services()) {
    int best = -1;
    if (&service == exact) {
      best = kExactScore;
    } else {
      std::vector<std::string> texts = {service.name, service.id};
      texts.insert(texts.end(), service.aliases.begin(), service.aliases.end());
      for (const std::string& text : texts) {
        if (auto match = palette::FuzzyMatch(q, base::UTF8ToUTF16(text))) {
          // A shorter text with the same matches is a tighter fit.
          best = std::max(best, match->score * 4 - static_cast<int>(text.size()));
        }
      }
    }
    if (best < 0) {
      continue;
    }
    results.push_back(
        {service.id, base::UTF8ToUTF16(service.name),
         GURL(ServiceCatalog::ConsoleUrl(
             service, IsRegionName(region) ? region : std::string_view())),
         best});
  }
  std::ranges::stable_sort(results, std::ranges::greater(),
                           &ServiceSuggestion::score);
  if (results.size() > max_results) {
    results.resize(max_results);
  }
  return results;
}

bool IsConsoleUrl(const GURL& url) {
  if (!url.SchemeIs("https")) {
    return false;
  }
  for (std::string_view host : kConsoleHosts) {
    if (url.DomainIs(host)) {
      return true;
    }
  }
  return false;
}

std::string RegionFromConsoleUrl(const GURL& url) {
  if (!IsConsoleUrl(url)) {
    return std::string();
  }
  std::string region;
  if (net::GetValueForKeyInQuery(url, "region", &region) &&
      IsRegionName(region)) {
    return region;
  }
  const std::string_view host = url.host();
  for (std::string_view console : kConsoleHosts) {
    if (host.size() > console.size() + 1 && host.ends_with(console) &&
        host[host.size() - console.size() - 1] == '.') {
      std::string_view prefix = host.substr(0, host.size() - console.size() - 1);
      // "us-east-1" or "us-east-1.signin" style prefixes: take the last label.
      const size_t dot = prefix.rfind('.');
      std::string_view label =
          dot == std::string_view::npos ? prefix : prefix.substr(dot + 1);
      if (IsRegionName(label) && label.find('-') != std::string_view::npos) {
        return std::string(label);
      }
    }
  }
  return std::string();
}

const std::vector<AwsRegion>& GetAwsRegions() {
  static const base::NoDestructor<std::vector<AwsRegion>> regions({
      {"us-east-1", "US East (N. Virginia)"},
      {"us-east-2", "US East (Ohio)"},
      {"us-west-1", "US West (N. California)"},
      {"us-west-2", "US West (Oregon)"},
      {"af-south-1", "Africa (Cape Town)"},
      {"ap-east-1", "Asia Pacific (Hong Kong)"},
      {"ap-south-1", "Asia Pacific (Mumbai)"},
      {"ap-south-2", "Asia Pacific (Hyderabad)"},
      {"ap-southeast-1", "Asia Pacific (Singapore)"},
      {"ap-southeast-2", "Asia Pacific (Sydney)"},
      {"ap-southeast-3", "Asia Pacific (Jakarta)"},
      {"ap-southeast-4", "Asia Pacific (Melbourne)"},
      {"ap-southeast-5", "Asia Pacific (Malaysia)"},
      {"ap-southeast-7", "Asia Pacific (Thailand)"},
      {"ap-northeast-1", "Asia Pacific (Tokyo)"},
      {"ap-northeast-2", "Asia Pacific (Seoul)"},
      {"ap-northeast-3", "Asia Pacific (Osaka)"},
      {"ca-central-1", "Canada (Central)"},
      {"ca-west-1", "Canada West (Calgary)"},
      {"eu-central-1", "Europe (Frankfurt)"},
      {"eu-central-2", "Europe (Zurich)"},
      {"eu-west-1", "Europe (Ireland)"},
      {"eu-west-2", "Europe (London)"},
      {"eu-west-3", "Europe (Paris)"},
      {"eu-south-1", "Europe (Milan)"},
      {"eu-south-2", "Europe (Spain)"},
      {"eu-north-1", "Europe (Stockholm)"},
      {"il-central-1", "Israel (Tel Aviv)"},
      {"me-south-1", "Middle East (Bahrain)"},
      {"me-central-1", "Middle East (UAE)"},
      {"mx-central-1", "Mexico (Central)"},
      {"sa-east-1", "South America (Sao Paulo)"},
  });
  return *regions;
}

const AwsRegion* FindAwsRegion(std::string_view id) {
  for (const AwsRegion& region : GetAwsRegions()) {
    if (region.id == id) {
      return &region;
    }
  }
  return nullptr;
}

GURL WithConsoleRegion(const GURL& url, std::string_view region) {
  if (!IsConsoleUrl(url) || !FindAwsRegion(region)) {
    return GURL();
  }
  GURL result = url;
  const std::string old_region = RegionFromConsoleUrl(url);
  const std::string host(url.host());
  if (!old_region.empty() && host.starts_with(old_region + ".")) {
    GURL::Replacements replace_host;
    const std::string new_host =
        std::string(region) + host.substr(old_region.size());
    replace_host.SetHostStr(new_host);
    result = result.ReplaceComponents(replace_host);
  }
  return net::AppendOrReplaceQueryParameter(result, "region",
                                            std::string(region));
}

}  // namespace bhahma::aws
