// Copyright 2026 The Bhahma Authors.

#include "bhahma/components/aws/arn.h"

#include <algorithm>
#include <array>

namespace bhahma::aws {

namespace {

// Real ARNs are far shorter; this bounds work on pasted junk.
constexpr size_t kMaxArnLength = 2048;

constexpr std::array<std::string_view, 3> kPartitions = {"aws", "aws-cn",
                                                         "aws-us-gov"};

// Services whose resource part is a bare name (optionally ":<subscription-id>"
// for SNS), not "<type>/<id>" or "<type>:<id>".
constexpr std::array<std::string_view, 2> kUntypedServices = {"sns", "sqs"};

bool IsAsciiWhitespace(char c) {
  return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f' ||
         c == '\v';
}

std::string_view TrimAsciiWhitespace(std::string_view s) {
  while (!s.empty() && IsAsciiWhitespace(s.front())) {
    s.remove_prefix(1);
  }
  while (!s.empty() && IsAsciiWhitespace(s.back())) {
    s.remove_suffix(1);
  }
  return s;
}

bool IsLowerAlnumOrDash(std::string_view s) {
  return std::all_of(s.begin(), s.end(), [](char c) {
    return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-';
  });
}

bool IsValidAccountId(std::string_view s) {
  if (s.empty() || s == "aws") {
    return true;
  }
  return s.size() == 12 && std::all_of(s.begin(), s.end(), [](char c) {
           return c >= '0' && c <= '9';
         });
}

template <size_t N>
bool Contains(const std::array<std::string_view, N>& list,
              std::string_view value) {
  return std::find(list.begin(), list.end(), value) != list.end();
}

// Fills resource_type / resource_id. Returns false if the resource is malformed
// (a type with an empty id, e.g. "role/").
bool SplitResource(Arn& arn) {
  const std::string_view resource = arn.resource;

  if (arn.service == "s3" && arn.region.empty() && arn.account_id.empty()) {
    arn.resource_type =
        resource.find('/') == std::string_view::npos ? "bucket" : "object";
    arn.resource_id = arn.resource;
    return resource.front() != '/';
  }

  if (Contains(kUntypedServices, arn.service)) {
    arn.resource_id = arn.resource;
    return true;
  }

  const size_t sep = resource.find_first_of("/:");
  if (sep == std::string_view::npos) {
    arn.resource_id = arn.resource;
    return true;
  }
  if (sep == 0 || sep + 1 == resource.size()) {
    return false;
  }
  arn.resource_type = std::string(resource.substr(0, sep));
  arn.resource_id = std::string(resource.substr(sep + 1));
  return true;
}

}  // namespace

bool IsKnownPartition(std::string_view partition) {
  return Contains(kPartitions, partition);
}

std::optional<Arn> ParseArn(std::string_view text) {
  text = TrimAsciiWhitespace(text);
  if (text.empty() || text.size() > kMaxArnLength) {
    return std::nullopt;
  }
  // No whitespace or control characters anywhere inside an ARN.
  for (char c : text) {
    if (static_cast<unsigned char>(c) < 0x20 || c == ' ' || c == 0x7f) {
      return std::nullopt;
    }
  }

  // The first five fields are colon-terminated; the resource may contain colons.
  std::array<std::string_view, 5> fields;
  size_t pos = 0;
  for (std::string_view& field : fields) {
    const size_t colon = text.find(':', pos);
    if (colon == std::string_view::npos) {
      return std::nullopt;
    }
    field = text.substr(pos, colon - pos);
    pos = colon + 1;
  }
  const std::string_view resource = text.substr(pos);

  const auto [prefix, partition, service, region, account_id] = fields;
  if (prefix != "arn" || !IsKnownPartition(partition) || service.empty() ||
      !IsLowerAlnumOrDash(service) || !IsLowerAlnumOrDash(region) ||
      !IsValidAccountId(account_id) || resource.empty()) {
    return std::nullopt;
  }

  Arn arn;
  arn.partition = std::string(partition);
  arn.service = std::string(service);
  arn.region = std::string(region);
  arn.account_id = std::string(account_id);
  arn.resource = std::string(resource);
  if (!SplitResource(arn)) {
    return std::nullopt;
  }
  return arn;
}

}  // namespace bhahma::aws
