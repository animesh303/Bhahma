// Copyright 2026 The Bhahma Authors.

#include "bhahma/components/url/bhahma_scheme.h"

#include <cctype>

namespace bhahma {

namespace {

bool StartsWithIgnoringCase(std::string_view text, std::string_view prefix) {
  if (text.size() < prefix.size()) {
    return false;
  }
  for (size_t i = 0; i < prefix.size(); ++i) {
    if (std::tolower(static_cast<unsigned char>(text[i])) != prefix[i]) {
      return false;
    }
  }
  return true;
}

bool IsHostChar(char c) {
  return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-';
}

}  // namespace

std::optional<std::string> MapBhahmaSchemeToChrome(std::string_view text) {
  constexpr std::string_view kPrefix = "bhahma:";
  if (!StartsWithIgnoringCase(text, kPrefix)) {
    return std::nullopt;
  }
  std::string_view rest = text.substr(kPrefix.size());
  if (rest.starts_with("//")) {
    rest.remove_prefix(2);
  }

  // The host runs up to the first path, query or fragment delimiter. A ':'
  // inside it means a wrapped URL ("bhahma://https://...") or a port, neither
  // of which is an internal page.
  size_t host_end = rest.find_first_of("/?#");
  std::string_view host_part = rest.substr(0, host_end);
  if (host_part.empty()) {
    return std::nullopt;
  }
  std::string host;
  for (char c : host_part) {
    char lower = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    if (!IsHostChar(lower)) {
      return std::nullopt;
    }
    host.push_back(lower);
  }

  std::string url = "chrome://bhahma-" + host;
  if (host_end != std::string_view::npos) {
    url.append(rest.substr(host_end));
  }
  return url;
}

}  // namespace bhahma
