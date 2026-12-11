// Copyright 2026 The Bhahma Authors.

#include "bhahma/components/aws/cli_version.h"

namespace bhahma::aws {
namespace {

bool IsDigit(char c) {
  return c >= '0' && c <= '9';
}

// Reads a run of digits at `pos`, advancing it. Nullopt if there is none or it
// is implausibly long.
std::optional<int> ReadNumber(std::string_view text, size_t& pos) {
  const size_t start = pos;
  int value = 0;
  while (pos < text.size() && IsDigit(text[pos])) {
    if (pos - start >= 6) {
      return std::nullopt;
    }
    value = value * 10 + (text[pos] - '0');
    ++pos;
  }
  if (pos == start) {
    return std::nullopt;
  }
  return value;
}

}  // namespace

std::optional<CliVersion> ParseCliVersion(std::string_view output) {
  constexpr std::string_view kPrefix = "aws-cli/";
  const size_t found = output.find(kPrefix);
  if (found == std::string_view::npos) {
    return std::nullopt;
  }
  const size_t start = found + kPrefix.size();
  size_t pos = start;
  CliVersion version;
  std::optional<int> major = ReadNumber(output, pos);
  if (!major) {
    return std::nullopt;
  }
  version.major = *major;
  for (int* part : {&version.minor, &version.patch}) {
    if (pos + 1 >= output.size() || output[pos] != '.' ||
        !IsDigit(output[pos + 1])) {
      break;
    }
    ++pos;
    std::optional<int> number = ReadNumber(output, pos);
    if (!number) {
      return std::nullopt;
    }
    *part = *number;
  }
  version.text = std::string(output.substr(start, pos - start));
  return version;
}

}  // namespace bhahma::aws
