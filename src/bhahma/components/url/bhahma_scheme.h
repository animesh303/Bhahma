// Copyright 2026 The Bhahma Authors.
//
// bhahma://<page> is what users type for Bhahma's internal pages. Each page
// is served as chrome://bhahma-<page>, because upstream already owns some of
// the short hosts (chrome://performance opens Settings).

#ifndef BHAHMA_COMPONENTS_URL_BHAHMA_SCHEME_H_
#define BHAHMA_COMPONENTS_URL_BHAHMA_SCHEME_H_

#include <optional>
#include <string>
#include <string_view>

namespace bhahma {

inline constexpr char kBhahmaScheme[] = "bhahma";

// bhahma://performance (LEAN-R9).
inline constexpr char kPerformanceHost[] = "bhahma-performance";
inline constexpr char kPerformanceURL[] = "chrome://bhahma-performance/";

// The local new tab page (NAV-R7). chrome://newtab is rewritten to it.
inline constexpr char kNtpHost[] = "bhahma-ntp";
inline constexpr char kNtpURL[] = "chrome://bhahma-ntp/";
// chrome://bhahma-arn/?arn=ARN redirects to the ARN's console page (PAL-R7).
inline constexpr char kArnHost[] = "bhahma-arn";
inline constexpr char kArnURL[] = "chrome://bhahma-arn/";
// bhahma://settings/aws (CONT-R7, GUARD-R1): containers, environment rules
// and console guard diagnostics.
inline constexpr char kSettingsHost[] = "bhahma-settings";
inline constexpr char kSettingsAwsURL[] = "chrome://bhahma-settings/aws";
// COMPAT-R6: bhahma://import.
inline constexpr char kImportHost[] = "bhahma-import";
inline constexpr char kImportURL[] = "chrome://bhahma-import/";

// PKG-R3: bhahma://about.
inline constexpr char kAboutHost[] = "bhahma-about";
inline constexpr char kAboutURL[] = "chrome://bhahma-about/";

// Maps typed text such as "bhahma://performance", "BHAHMA:performance/x?y" or
// "bhahma://performance#z" to "chrome://bhahma-performance/x?y" (and so on).
// Returns std::nullopt for anything else, including the Windows direct-launch
// form "bhahma://https://example.com", which wraps a full URL and is handled
// by Chromium's direct-launch code. `text` must already be trimmed.
std::optional<std::string> MapBhahmaSchemeToChrome(std::string_view text);

}  // namespace bhahma

#endif  // BHAHMA_COMPONENTS_URL_BHAHMA_SCHEME_H_
