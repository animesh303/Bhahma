// Copyright 2026 The Bhahma Authors.

#include "bhahma/browser/containers/container_identity.h"

#include <vector>

#include "base/hash/hash.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "bhahma/browser/autocomplete/aws_suggestions.h"
#include "bhahma/browser/containers/container_tab_helper.h"
#include "content/public/browser/web_contents.h"

namespace bhahma::containers {

namespace {

constexpr SkColor kBandColors[] = {
    SkColorSetRGB(0x1A, 0x73, 0xE8),  // blue
    SkColorSetRGB(0x00, 0x9E, 0x9E),  // turquoise
    SkColorSetRGB(0x1E, 0x8E, 0x3E),  // green
    SkColorSetRGB(0xF2, 0xB4, 0x00),  // yellow
    SkColorSetRGB(0xF2, 0x7B, 0x00),  // orange
    SkColorSetRGB(0xD9, 0x30, 0x25),  // red
    SkColorSetRGB(0xD8, 0x1B, 0x96),  // pink
    SkColorSetRGB(0x8E, 0x3C, 0xD6),  // purple
};
static_assert(std::size(kBandColors) == std::size(kBandColorNames));

std::u16string_view EnvLabel(aws::AwsEnv env) {
  switch (env) {
    case aws::AwsEnv::kProd:
      return u"PROD";
    case aws::AwsEnv::kStaging:
      return u"STAGING";
    case aws::AwsEnv::kDev:
    case aws::AwsEnv::kUnknown:
      return u"";
  }
  return u"";
}

}  // namespace

std::optional<SkColor> BandColorForName(std::string_view name) {
  for (size_t i = 0; i < std::size(kBandColorNames); ++i) {
    if (base::EqualsCaseInsensitiveASCII(name, kBandColorNames[i])) {
      return kBandColors[i];
    }
  }
  return std::nullopt;
}

SkColor BandColor(std::string_view color_name,
                  std::string_view account_id,
                  std::string_view profile_name) {
  if (std::optional<SkColor> named = BandColorForName(color_name)) {
    return *named;
  }
  const std::string_view key = account_id.empty() ? profile_name : account_id;
  // PersistentHash is stable across runs and versions.
  return kBandColors[base::PersistentHash(key) % std::size(kBandColors)];
}

std::optional<SkColor> EnvTint(aws::AwsEnv env) {
  switch (env) {
    case aws::AwsEnv::kProd:
      return kProdColor;
    case aws::AwsEnv::kStaging:
      return kStagingColor;
    case aws::AwsEnv::kDev:
    case aws::AwsEnv::kUnknown:
      return std::nullopt;
  }
  return std::nullopt;
}

std::u16string ContainerIdentity::ChipText() const {
  std::vector<std::u16string> parts;
  if (!EnvLabel(env).empty()) {
    parts.emplace_back(EnvLabel(env));
  }
  for (const std::string* part : {&profile, &account_id, &role, &region}) {
    if (!part->empty()) {
      parts.push_back(base::UTF8ToUTF16(*part));
    }
  }
  return base::JoinString(parts, u" · ");
}

std::u16string ContainerIdentity::AccessibleName() const {
  std::u16string name = u"AWS container " + base::UTF8ToUTF16(profile);
  switch (env) {
    case aws::AwsEnv::kProd:
      name += u", production";
      break;
    case aws::AwsEnv::kStaging:
      name += u", staging";
      break;
    case aws::AwsEnv::kDev:
      name += u", development";
      break;
    case aws::AwsEnv::kUnknown:
      break;
  }
  if (!account_id.empty()) {
    name += u", account " + base::UTF8ToUTF16(account_id);
  }
  if (!role.empty()) {
    name += u", role " + base::UTF8ToUTF16(role);
  }
  if (!region.empty()) {
    name += u", region " + base::UTF8ToUTF16(region);
  }
  return name;
}

SkColor ContainerIdentity::BandFor(bool active) const {
  if (active) {
    if (std::optional<SkColor> tint = EnvTint(env)) {
      return *tint;
    }
  }
  return band;
}

std::optional<ContainerIdentity> IdentityForContents(
    content::WebContents* contents,
    const GURL& url) {
  if (!contents) {
    return std::nullopt;
  }
  const ContainerTabHelper* helper =
      ContainerTabHelper::FromWebContents(contents);
  if (!helper || !helper->aws_profile()) {
    return std::nullopt;
  }
  const aws::AwsProfile& profile = *helper->aws_profile();
  ContainerIdentity identity;
  identity.profile = profile.name;
  identity.account_id = profile.account_id;
  identity.role = profile.role_name;
  identity.region = aws::RegionFromConsoleUrl(url);
  if (identity.region.empty()) {
    identity.region = profile.region;
  }
  identity.label = helper->container_label();
  identity.env = helper->env();
  identity.band = BandColor(
      helper->container_color().empty() ? profile.color_hint
                                        : helper->container_color(),
      profile.account_id, profile.name);
  return identity;
}

std::optional<ContainerIdentity> IdentityForContents(
    content::WebContents* contents) {
  return IdentityForContents(contents,
                             contents ? contents->GetVisibleURL() : GURL());
}

}  // namespace bhahma::containers
