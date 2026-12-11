// Copyright 2026 The Bhahma Authors.

#include "bhahma/browser/containers/container_tab_helper.h"

#include <utility>

#include "bhahma/browser/aws/aws_profile_service_factory.h"
#include "bhahma/browser/containers/container_service.h"
#include "bhahma/browser/guardrails/console_guard.h"
#include "bhahma/browser/guardrails/env_rules.h"
#include "chrome/browser/profiles/profile.h"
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

  aws_profile_.reset();
  env_ = aws::AwsEnv::kUnknown;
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

  if (aws_profile_) {
    guardrails::SetConsoleGuardContext(
        &GetWebContents(),
        guardrails::ContextForAwsProfile(*aws_profile_,
                                         std::string(aws::EnvName(env_))));
  } else {
    guardrails::SetConsoleGuardContext(&GetWebContents(), std::nullopt);
  }
}

void ContainerTabHelper::OnAwsProfilesChanged() {
  Update();
}

WEB_CONTENTS_USER_DATA_KEY_IMPL(ContainerTabHelper);

}  // namespace bhahma::containers
