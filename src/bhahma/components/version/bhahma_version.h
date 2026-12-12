// Copyright 2026 The Bhahma Authors.
//
// Bhahma's version (PKG-R3): <chromium major>.<chromium minor>.<bhahma
// build>.<patch>, from //chrome/VERSION and //bhahma/VERSION. chrome/VERSION
// itself stays upstream's, so the user agent, extension version checks and
// the install folder keep Chromium's version.

#ifndef BHAHMA_COMPONENTS_VERSION_BHAHMA_VERSION_H_
#define BHAHMA_COMPONENTS_VERSION_BHAHMA_VERSION_H_

#include <optional>
#include <string_view>
#include <vector>

namespace bhahma {

// "160.0.1.0".
std::string_view BhahmaVersion();
// The Chromium tag Bhahma is built on, "160.0.8195.19".
std::string_view ChromiumVersion();

// Dotted numeric version comparison for the update check (PKG-R5): returns
// <0, 0 or >0, or nullopt if either is not 1-4 dot-separated numbers.
std::optional<int> CompareVersions(std::string_view a, std::string_view b);

}  // namespace bhahma

#endif  // BHAHMA_COMPONENTS_VERSION_BHAHMA_VERSION_H_
