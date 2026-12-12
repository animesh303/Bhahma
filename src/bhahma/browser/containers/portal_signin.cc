// Copyright 2026 The Bhahma Authors.

#include "bhahma/browser/containers/portal_signin.h"

#include <memory>
#include <utility>
#include <vector>

#include "base/functional/bind.h"
#include "base/location.h"
#include "base/memory/weak_ptr.h"
#include "base/strings/string_util.h"
#include "base/task/sequenced_task_runner.h"
#include "bhahma/browser/aws/aws_mode.h"
#include "bhahma/browser/aws/aws_profile_service.h"
#include "bhahma/browser/aws/aws_profile_service_factory.h"
#include "bhahma/browser/containers/container_service.h"
#include "chrome/browser/profiles/profile.h"
#include "components/tabs/public/tab_interface.h"
#include "content/public/browser/navigation_handle.h"
#include "content/public/browser/navigation_throttle.h"
#include "content/public/browser/navigation_throttle_registry.h"
#include "content/public/browser/web_contents.h"
#include "net/base/url_util.h"

namespace bhahma::containers {
namespace {

bool IsAccountId(std::string_view s) {
  return s.size() == 12 && std::ranges::all_of(s, base::IsAsciiDigit<char>);
}

bool IsPortalHost(const GURL& url) {
  return url.SchemeIs(url::kHttpsScheme) &&
         (url.DomainIs("awsapps.com") || url.DomainIs("app.aws"));
}

std::optional<PortalRole> RoleFromQuery(const GURL& url) {
  PortalRole role;
  if (!net::GetValueForKeyInQuery(url, "account_id", &role.account_id) ||
      !net::GetValueForKeyInQuery(url, "role_name", &role.role_name) ||
      !IsAccountId(role.account_id) || role.role_name.empty() ||
      role.role_name.find('/') != std::string::npos) {
    return std::nullopt;
  }
  return role;
}

// Opens `url` in the container for `role` next to `tab`'s window, then closes
// `tab` if it was only the portal's sign-in step.
void MoveToContainer(base::WeakPtr<content::WebContents> weak_contents,
                     PortalRole role,
                     GURL url) {
  content::WebContents* contents = weak_contents.get();
  if (!contents) {
    return;
  }
  tabs::TabInterface* tab = tabs::TabInterface::MaybeGetFromContents(contents);
  Profile* profile = Profile::FromBrowserContext(contents->GetBrowserContext());
  ContainerService* containers = ContainerServiceFactory::GetForProfile(profile);
  if (!tab || !containers) {
    return;
  }
  // A CLI profile for the same account and role shares its container.
  std::string name = PortalProfileName(role);
  if (aws::AwsProfileService* profiles =
          aws::AwsProfileServiceFactory::GetForProfile(profile)) {
    for (const aws::AwsProfile& candidate : profiles->GetProfiles()) {
      if (candidate.account_id == role.account_id &&
          candidate.role_name == role.role_name) {
        name = candidate.name;
        break;
      }
    }
  }
  const Container container = containers->EnsureForProfile(name);
  if (!containers->OpenTab(tab->GetBrowserWindowInterface(), container.id,
                           url)) {
    return;
  }
  if (PortalRoleFromUrl(contents->GetLastCommittedURL())) {
    tab->Close();
  }
}

class PortalSignInThrottle : public content::NavigationThrottle {
 public:
  explicit PortalSignInThrottle(content::NavigationThrottleRegistry& registry)
      : content::NavigationThrottle(registry) {}

  ThrottleCheckResult WillStartRequest() override { return Check(); }
  ThrottleCheckResult WillRedirectRequest() override { return Check(); }
  const char* GetNameForLogging() override { return "PortalSignInThrottle"; }

 private:
  ThrottleCheckResult Check() {
    const GURL& url = navigation_handle()->GetURL();
    if (!IsFederationLogin(url)) {
      return PROCEED;
    }
    content::WebContents* contents = navigation_handle()->GetWebContents();
    // The portal page that asked for the token names the role. It is the
    // tab's page, or the start of this navigation's redirects.
    std::optional<PortalRole> role =
        PortalRoleFromUrl(contents->GetLastCommittedURL());
    if (!role) {
      const std::vector<GURL>& chain = navigation_handle()->GetRedirectChain();
      if (!chain.empty()) {
        role = PortalRoleFromUrl(chain.front());
      }
    }
    if (!role) {
      return PROCEED;
    }
    // Opening tabs and closing this one cannot happen inside the throttle.
    base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
        FROM_HERE, base::BindOnce(&MoveToContainer, contents->GetWeakPtr(),
                                  std::move(*role), url));
    return CANCEL_AND_IGNORE;
  }
};

}  // namespace

std::optional<PortalRole> PortalRoleFromUrl(const GURL& url) {
  if (!url.is_valid() || !IsPortalHost(url)) {
    return std::nullopt;
  }
  if (std::optional<PortalRole> role = RoleFromQuery(url)) {
    return role;
  }
  // "#/console?account_id=…&role_name=…": read the fragment's query.
  const std::string_view ref = url.ref();
  const size_t question = ref.find('?');
  if (question == std::string_view::npos) {
    return std::nullopt;
  }
  return RoleFromQuery(
      GURL("https://portal.invalid/?" + std::string(ref.substr(question + 1))));
}

bool IsFederationLogin(const GURL& url) {
  if (!url.is_valid() || !url.SchemeIs(url::kHttpsScheme) ||
      !url.DomainIs("signin.aws.amazon.com") || url.path() != "/federation") {
    return false;
  }
  std::string action, token;
  return net::GetValueForKeyInQuery(url, "Action", &action) &&
         base::EqualsCaseInsensitiveASCII(action, "login") &&
         net::GetValueForKeyInQuery(url, "SigninToken", &token) &&
         !token.empty();
}

std::string PortalProfileName(const PortalRole& role) {
  return role.account_id + "/" + role.role_name;
}

std::optional<aws::AwsProfile> PortalProfileFromName(std::string_view name) {
  const size_t slash = name.find('/');
  if (slash == std::string_view::npos ||
      !IsAccountId(name.substr(0, slash)) || slash + 1 >= name.size() ||
      name.find('/', slash + 1) != std::string_view::npos) {
    return std::nullopt;
  }
  aws::AwsProfile profile;
  profile.name = std::string(name);
  profile.account_id = std::string(name.substr(0, slash));
  profile.role_name = std::string(name.substr(slash + 1));
  return profile;
}

void MaybeAddPortalSignInThrottle(
    content::NavigationThrottleRegistry& registry) {
  content::NavigationHandle& handle = registry.GetNavigationHandle();
  if (!handle.IsInPrimaryMainFrame()) {
    return;
  }
  content::WebContents* contents = handle.GetWebContents();
  Profile* profile = Profile::FromBrowserContext(contents->GetBrowserContext());
  if (profile->IsOffTheRecord() || !aws::IsAwsModeEnabled(*profile->GetPrefs()) ||
      ContainerIdForContents(contents)) {
    return;
  }
  registry.AddThrottle(std::make_unique<PortalSignInThrottle>(registry));
}

}  // namespace bhahma::containers
