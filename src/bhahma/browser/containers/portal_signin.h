// Copyright 2026 The Bhahma Authors.
//
// CONT-R9: consoles opened from the AWS access portal (IAM Identity Center)
// open in a container for their account and role, with no AWS CLI profile.
//
// The portal opens each console in a new tab at a link that names the
// account and role ("…awsapps.com/start/#/console?account_id=…&role_name=…").
// That page gets a one-time sign-in token and sends the tab to the AWS
// federation endpoint (signin.aws.amazon.com/federation?Action=login&
// SigninToken=…). A navigation throttle stops that request before it is sent,
// opens the same link in the role's container, and closes the portal tab.
// The token is used only once, in the container. Bhahma never sees or keeps
// the portal's own sign-in.

#ifndef BHAHMA_BROWSER_CONTAINERS_PORTAL_SIGNIN_H_
#define BHAHMA_BROWSER_CONTAINERS_PORTAL_SIGNIN_H_

#include <optional>
#include <string>
#include <string_view>

#include "bhahma/components/aws/aws_profile.h"
#include "url/gurl.h"

namespace content {
class NavigationThrottleRegistry;
}

namespace bhahma::containers {

struct PortalRole {
  std::string account_id;  // 12 digits.
  std::string role_name;

  bool operator==(const PortalRole&) const = default;
};

// The account and role an access portal console link names: an https page on
// *.awsapps.com or *.app.aws with account_id and role_name in its query or
// in its fragment's query.
std::optional<PortalRole> PortalRoleFromUrl(const GURL& url);

// An AWS federation sign-in link: https, host signin.aws.amazon.com (or a
// regional *.signin.aws.amazon.com), path /federation, Action=login and a
// SigninToken.
bool IsFederationLogin(const GURL& url);

// The container key for a portal role, "<account>/<role>", and back: the
// profile record the container's band, chip and guardrails use when no AWS
// CLI profile has that name.
std::string PortalProfileName(const PortalRole& role);
std::optional<aws::AwsProfile> PortalProfileFromName(std::string_view name);

// Adds the throttle for main-frame navigations of normal (non-container) tabs
// while AWS mode is on. Hook patch 0025.
void MaybeAddPortalSignInThrottle(
    content::NavigationThrottleRegistry& registry);

}  // namespace bhahma::containers

#endif  // BHAHMA_BROWSER_CONTAINERS_PORTAL_SIGNIN_H_
