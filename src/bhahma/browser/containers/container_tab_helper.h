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

#include "base/memory/weak_ptr.h"
#include "base/scoped_observation.h"
#include "base/timer/timer.h"
#include "base/values.h"
#include "bhahma/browser/aws/aws_profile_service.h"
#include "bhahma/components/aws/aws_profile.h"
#include "bhahma/components/aws/env_classifier.h"
#include "content/public/browser/web_contents_observer.h"
#include "content/public/browser/web_contents_user_data.h"

namespace bhahma::containers {

// Hook (patch 0017): called once for every new tab.
void OnTabCreated(content::WebContents* contents);

class ContainerTabHelper
    : public content::WebContentsUserData<ContainerTabHelper>,
      public content::WebContentsObserver,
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
  // The container's colour name (CONT-R6); empty to use the profile's
  // bhahma_color, else the account hash.
  const std::string& container_color() const { return container_color_; }
  // The tab's label (CONT-R6 AC3): the container's name from settings, else
  // the account name the console showed, else empty.
  const std::string& container_label() const { return container_label_; }

  // Tests: account checks run at a tenth of their delays, and how many have
  // run on the current page.
  static void SetFastAccountChecksForTesting(bool fast);
  size_t account_checks_for_testing() const { return account_checks_; }
  bool account_check_pending_for_testing() const {
    return account_check_timer_.IsRunning() || reading_account_;
  }

  // Re-reads the container, profile and environment. When they change, asks
  // the tab strip and location bar to redraw the band and chip (CONT-R6).
  void Update();

 private:
  friend class content::WebContentsUserData<ContainerTabHelper>;
  ContainerTabHelper(content::WebContents* contents, std::string container_id);

  // aws::AwsProfileService::Observer:
  void OnAwsProfilesChanged() override;

  // content::WebContentsObserver: console pages are checked for the account
  // they are signed in to (GUARD-R5).
  void PrimaryPageChanged(content::Page& page) override;
  void DidFinishLoad(content::RenderFrameHost* render_frame_host,
                     const GURL& validated_url) override;

  // Reads the account the console header shows, a few times while the
  // console renders, and warns once if it is not the container's.
  void ScheduleAccountCheck();
  void CheckAccount();
  void OnAccountRead(base::Value result);

  const std::string container_id_;
  std::string container_color_;
  std::string container_label_;
  std::optional<aws::AwsProfile> aws_profile_;
  aws::AwsEnv env_ = aws::AwsEnv::kUnknown;
  base::ScopedObservation<aws::AwsProfileService,
                          aws::AwsProfileService::Observer>
      observation_{this};
  base::OneShotTimer account_check_timer_;
  size_t account_checks_ = 0;
  bool reading_account_ = false;
  base::WeakPtrFactory<ContainerTabHelper> weak_factory_{this};

  WEB_CONTENTS_USER_DATA_KEY_DECL();
};

}  // namespace bhahma::containers

#endif  // BHAHMA_BROWSER_CONTAINERS_CONTAINER_TAB_HELPER_H_
