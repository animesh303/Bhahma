// Copyright 2026 The Bhahma Authors.

#include "bhahma/browser/containers/container_tab_helper.h"

#include <utility>

#include "bhahma/browser/aws/aws_profile_service_factory.h"
#include "bhahma/browser/containers/container_service.h"
#include "bhahma/browser/containers/portal_signin.h"
#include "bhahma/browser/autocomplete/aws_suggestions.h"
#include "bhahma/browser/guardrails/account_mismatch.h"
#include "bhahma/browser/guardrails/console_guard.h"
#include "bhahma/browser/guardrails/env_rules.h"
#include "base/functional/bind.h"
#include "base/time/time.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/common/chrome_isolated_world_ids.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/invalidate_type.h"
#include "content/public/browser/web_contents.h"

namespace bhahma::containers {

void OnTabCreated(content::WebContents* contents) {
  std::optional<std::string> id = ContainerIdForContents(contents);
  if (!id || ContainerTabHelper::FromWebContents(contents)) {
    return;
  }
  ContainerTabHelper::CreateForWebContents(contents, std::move(*id));
}

ContainerTabHelper::ContainerTabHelper(content::WebContents* contents,
                                       std::string container_id)
    : content::WebContentsUserData<ContainerTabHelper>(*contents),
      content::WebContentsObserver(contents),
      container_id_(std::move(container_id)) {
  Update();
}

ContainerTabHelper::~ContainerTabHelper() = default;

void ContainerTabHelper::Update() {
  Profile* profile =
      Profile::FromBrowserContext(GetWebContents().GetBrowserContext());
  ContainerService* containers = ContainerServiceFactory::GetForProfile(profile);
  aws::AwsProfileService* profiles =
      aws::AwsProfileServiceFactory::GetForProfile(profile);
  std::optional<Container> container =
      containers ? containers->Find(container_id_) : std::nullopt;

  const std::optional<aws::AwsProfile> old_profile = std::move(aws_profile_);
  const aws::AwsEnv old_env = env_;
  const std::string old_color = container_color_;
  aws_profile_.reset();
  env_ = aws::AwsEnv::kUnknown;
  container_color_ = container ? container->color : std::string();
  if (profiles && !observation_.IsObserving()) {
    // Observing loads the config if needed, and keeps the environment in
    // step when the file changes.
    observation_.Observe(profiles);
  }
  if (container && profiles && profiles->loaded()) {
    if (const aws::AwsProfile* found =
            profiles->FindProfile(container->profile)) {
      aws_profile_ = *found;
      env_ = guardrails::ClassifyProfile(*found, *profile->GetPrefs());
    }
  }
  if (container && !aws_profile_) {
    // A container opened from the AWS access portal has no CLI profile; its
    // name holds the account and role (CONT-R9).
    if (std::optional<aws::AwsProfile> portal =
            PortalProfileFromName(container->profile)) {
      aws_profile_ = std::move(*portal);
      env_ = guardrails::ClassifyProfile(*aws_profile_, *profile->GetPrefs());
    }
  }

  if (aws_profile_) {
    guardrails::SetConsoleGuardContext(
        &GetWebContents(),
        guardrails::ContextForAwsProfile(*aws_profile_,
                                         std::string(aws::EnvName(env_))));
  } else {
    guardrails::SetConsoleGuardContext(&GetWebContents(), std::nullopt);
  }

  const bool changed = old_env != env_ || old_color != container_color_ ||
                       old_profile.has_value() != aws_profile_.has_value() ||
                       (old_profile && *old_profile != *aws_profile_);
  if (changed && GetWebContents().GetDelegate()) {
    // The tab redraws its band; the location bar, its chip.
    GetWebContents().NotifyNavigationStateChanged(
        static_cast<content::InvalidateTypes>(content::INVALIDATE_TYPE_TAB |
                                              content::INVALIDATE_TYPE_URL));
  }
}

void ContainerTabHelper::OnAwsProfilesChanged() {
  Update();
}

namespace {
// Console pages render their header after load; look a few times.
constexpr base::TimeDelta kAccountCheckDelays[] = {
    base::Milliseconds(500), base::Seconds(2), base::Seconds(5),
    base::Seconds(10)};
bool g_fast_account_checks = false;
}  // namespace

// static
void ContainerTabHelper::SetFastAccountChecksForTesting(bool fast) {
  g_fast_account_checks = fast;
}

void ContainerTabHelper::PrimaryPageChanged(content::Page& page) {
  account_check_timer_.Stop();
  weak_factory_.InvalidateWeakPtrs();
  account_checks_ = 0;
  reading_account_ = false;
}

void ContainerTabHelper::DidFinishLoad(
    content::RenderFrameHost* render_frame_host,
    const GURL& validated_url) {
  if (!render_frame_host->IsInPrimaryMainFrame() || !aws_profile_ ||
      aws_profile_->account_id.empty() || !aws::IsConsoleUrl(validated_url)) {
    return;
  }
  account_checks_ = 0;
  ScheduleAccountCheck();
}

void ContainerTabHelper::ScheduleAccountCheck() {
  if (account_checks_ >= std::size(kAccountCheckDelays)) {
    return;
  }
  const base::TimeDelta delay = kAccountCheckDelays[account_checks_++];
  account_check_timer_.Start(FROM_HERE,
                             g_fast_account_checks ? delay / 10 : delay, this,
                             &ContainerTabHelper::CheckAccount);
}

void ContainerTabHelper::CheckAccount() {
  reading_account_ = true;
  GetWebContents().GetPrimaryMainFrame()->ExecuteJavaScriptInIsolatedWorld(
      guardrails::kReadConsoleAccountScript,
      base::BindOnce(&ContainerTabHelper::OnAccountRead,
                     weak_factory_.GetWeakPtr()),
      ISOLATED_WORLD_ID_CHROME_INTERNAL);
}

void ContainerTabHelper::OnAccountRead(base::Value result) {
  reading_account_ = false;
  const std::string* seen = result.GetIfString();
  if (!seen || seen->empty()) {
    ScheduleAccountCheck();
    return;
  }
  account_check_timer_.Stop();
  if (!aws_profile_ || aws_profile_->account_id.empty()) {
    return;
  }
  if (*seen != aws_profile_->account_id) {
    guardrails::ShowAccountMismatchInfoBar(&GetWebContents(), *seen,
                                           aws_profile_->account_id,
                                           aws_profile_->name);
  } else {
    guardrails::HideAccountMismatchInfoBar(&GetWebContents());
  }
}

WEB_CONTENTS_USER_DATA_KEY_IMPL(ContainerTabHelper);

}  // namespace bhahma::containers
