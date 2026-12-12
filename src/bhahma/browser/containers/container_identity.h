// Copyright 2026 The Bhahma Authors.
//
// What a container tab shows about its account (CONT-R6, GUARD-R2): the band
// colour and the account chip's text. The views in
// //bhahma/browser/ui/views/containers draw them; this part has no views
// dependency so it can be unit-tested.

#ifndef BHAHMA_BROWSER_CONTAINERS_CONTAINER_IDENTITY_H_
#define BHAHMA_BROWSER_CONTAINERS_CONTAINER_IDENTITY_H_

#include <optional>
#include <string>
#include <string_view>

#include "bhahma/components/aws/env_classifier.h"
#include "third_party/skia/include/core/SkColor.h"
#include "url/gurl.h"

namespace content {
class WebContents;
}

namespace bhahma::containers {

// The eight band colours. `bhahma_color` (or a container's colour) picks one
// by name; otherwise a stable hash of the account ID (else the profile name).
inline constexpr std::string_view kBandColorNames[] = {
    "blue", "turquoise", "green", "yellow",
    "orange", "red", "pink", "purple"};

// The colour for `name` (case-insensitive), or nullopt for an unknown name.
std::optional<SkColor> BandColorForName(std::string_view name);
// The colour for a container: `color_name` if it names one, else the hash of
// `account_id`, else of `profile_name`.
SkColor BandColor(std::string_view color_name,
                  std::string_view account_id,
                  std::string_view profile_name);

// Prod and staging tint the active tab's band and the frame (GUARD-R2).
inline constexpr SkColor kProdColor = SkColorSetRGB(0xD9, 0x30, 0x25);
inline constexpr SkColor kStagingColor = SkColorSetRGB(0xE3, 0x8B, 0x00);
std::optional<SkColor> EnvTint(aws::AwsEnv env);

struct ContainerIdentity {
  std::string profile;
  std::string account_id;
  std::string role;
  std::string region;  // From the visible console URL, else the profile's.
  // The container's name from settings, else the account name the console
  // showed; may be empty.
  std::string label;
  aws::AwsEnv env = aws::AwsEnv::kUnknown;
  SkColor band = SK_ColorTRANSPARENT;

  // "PROD · acme-prod · 111122223333 · Admin · eu-west-1"; empty parts are
  // left out.
  std::u16string ChipText() const;
  // "AWS container acme-prod, production, account 111122223333, role Admin,
  // region eu-west-1" (CONT-R6 AC2).
  std::u16string AccessibleName() const;
  // What tabs lead their title with (CONT-R6 AC3): the label, else the
  // profile name.
  const std::string& TabName() const { return label.empty() ? profile : label; }

  // The band to paint: the env tint for an active prod or staging tab, else
  // the container colour.
  SkColor BandFor(bool active) const;
};

// The identity of a container tab, from its ContainerTabHelper and `url`
// (normally the visible URL). Nullopt for normal tabs, and for container tabs
// whose profile is not loaded yet or no longer exists.
std::optional<ContainerIdentity> IdentityForContents(
    content::WebContents* contents,
    const GURL& url);
std::optional<ContainerIdentity> IdentityForContents(
    content::WebContents* contents);

}  // namespace bhahma::containers

#endif  // BHAHMA_BROWSER_CONTAINERS_CONTAINER_IDENTITY_H_
