// Copyright 2026 The Bhahma Authors.
//
// Per-tab container state (CONT-R3). Hook patch 0017 calls OnTabCreated() from
// TabFeatures::Init for every tab. Tabs in a container partition get a
// ContainerTabHelper, which looks up the container's AWS profile and its
// environment (GUARD-R1) and gives the console guard its context
// (GUARD-R3). The colour band and account chip (CONT-R6) read it too.

#ifndef BHAHMA_BROWSER_CONTAINERS_CONTAINER_TAB_HELPER_H_
#define BHAHMA_BROWSER_CONTAINERS_CONTAINER_TAB_HELPER_H_

#include <optional>
#include <string>

#include "base/scoped_observation.h"
#include "bhahma/browser/aws/aws_profile_service.h"
#include "bhahma/components/aws/aws_profile.h"
#include "bhahma/components/aws/env_classifier.h"
#include "content/public/browser/web_contents_user_data.h"

namespace bhahma::containers {

// Hook (patch 0017): called once for every new tab.
void OnTabCreated(content::WebContents* contents);

class ContainerTabHelper
    : public content::WebContentsUserData<ContainerTabHelper>,
      public aws::AwsProfileService::Observer {
 public:
  ContainerTabHelper(const ContainerTabHelper&) = delete;
  ContainerTabHelper& operator=(const ContainerTabHelper&) = delete;
  ~ContainerTabHelper() override;

  const std::string& container_id() const { return container_id_; }
  // The container's AWS profile once the config is loaded; null before, and
  // when the container or profile no longer exists.
  const aws::AwsProfile* aws_profile() const {
    return aws_profile_ ? &*aws_profile_ : nullptr;
  }
  aws::AwsEnv env() const { return env_; }

  // Re-reads the container, profile and environment.
  void Update();

 private:
  friend class content::WebContentsUserData<ContainerTabHelper>;
  ContainerTabHelper(content::WebContents* contents, std::string container_id);

  // aws::AwsProfileService::Observer:
  void OnAwsProfilesChanged() override;

  const std::string container_id_;
  std::optional<aws::AwsProfile> aws_profile_;
  aws::AwsEnv env_ = aws::AwsEnv::kUnknown;
  base::ScopedObservation<aws::AwsProfileService,
                          aws::AwsProfileService::Observer>
      observation_{this};

  WEB_CONTENTS_USER_DATA_KEY_DECL();
};

}  // namespace bhahma::containers

#endif  // BHAHMA_BROWSER_CONTAINERS_CONTAINER_TAB_HELPER_H_
