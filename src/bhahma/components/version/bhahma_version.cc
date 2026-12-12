// Copyright 2026 The Bhahma Authors.

#include "bhahma/components/version/bhahma_version.h"

#include <charconv>
#include <string>

#include "base/no_destructor.h"
#include "base/strings/string_number_conversions.h"

#include "bhahma/components/version/bhahma_version_values.h"

namespace bhahma {
namespace {

std::optional<std::vector<int>> Parse(std::string_view text) {
  std::vector<int> parts;
  while (true) {
    const size_t dot = text.find('.');
    const std::string_view part = text.substr(0, dot);
    int value = 0;
    if (part.empty() || part.size() > 9) {
      return std::nullopt;
    }
    auto [end, error] =
        std::from_chars(part.data(), part.data() + part.size(), value);
    if (error != std::errc() || end != part.data() + part.size()) {
      return std::nullopt;
    }
    parts.push_back(value);
    if (dot == std::string_view::npos) {
      break;
    }
    text.remove_prefix(dot + 1);
  }
  if (parts.size() > 4) {
    return std::nullopt;
  }
  return parts;
}

}  // namespace

std::string_view BhahmaVersion() {
  return BHAHMA_VERSION_STRING;
}

std::string_view ChromiumVersion() {
  static const base::NoDestructor<std::string> version(
      std::string(BHAHMA_CHROMIUM_MAJOR_MINOR_BUILD) + "." +
      base::NumberToString(BHAHMA_CHROME_VERSION_PATCH / 100));
  return *version;
}

bool InstallerVersionMatchesRelease() {
  return BHAHMA_CHROME_VERSION_PATCH % 100 ==
         BHAHMA_BUILD_NUMBER * 10 + BHAHMA_PATCH_NUMBER;
}

std::optional<int> CompareVersions(std::string_view a, std::string_view b) {
  std::optional<std::vector<int>> left = Parse(a);
  std::optional<std::vector<int>> right = Parse(b);
  if (!left || !right) {
    return std::nullopt;
  }
  for (size_t i = 0; i < 4; ++i) {
    const int x = i < left->size() ? (*left)[i] : 0;
    const int y = i < right->size() ? (*right)[i] : 0;
    if (x != y) {
      return x < y ? -1 : 1;
    }
  }
  return 0;
}

}  // namespace bhahma
