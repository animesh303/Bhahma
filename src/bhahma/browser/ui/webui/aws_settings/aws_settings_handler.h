// Copyright 2026 The Bhahma Authors.
//
// The Mojo handler behind bhahma://settings/aws.

#ifndef BHAHMA_BROWSER_UI_WEBUI_AWS_SETTINGS_AWS_SETTINGS_HANDLER_H_
#define BHAHMA_BROWSER_UI_WEBUI_AWS_SETTINGS_AWS_SETTINGS_HANDLER_H_

#include <vector>

#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#include "base/scoped_observation.h"
#include "bhahma/browser/aws/aws_profile_service.h"
#include "bhahma/browser/ui/webui/aws_settings/aws_settings.mojom.h"
#include "mojo/public/cpp/bindings/pending_receiver.h"
#include "mojo/public/cpp/bindings/receiver.h"

class Profile;

namespace content {
class WebContents;
}

namespace bhahma {

class AwsSettingsHandler : public aws_settings::mojom::PageHandler,
                           public aws::AwsProfileService::Observer {
 public:
  AwsSettingsHandler(
      Profile* profile,
      content::WebContents* web_contents,
      mojo::PendingReceiver<aws_settings::mojom::PageHandler> receiver);
  AwsSettingsHandler(const AwsSettingsHandler&) = delete;
  AwsSettingsHandler& operator=(const AwsSettingsHandler&) = delete;
  ~AwsSettingsHandler() override;

  // aws_settings::mojom::PageHandler:
  void GetState(GetStateCallback callback) override;
  void SetColor(const std::string& container_id,
                const std::string& color,
                SetColorCallback callback) override;
  void SetName(const std::string& container_id,
               const std::string& name,
               SetNameCallback callback) override;
  void ClearData(const std::string& container_id,
                 ClearDataCallback callback) override;
  void DeleteContainer(const std::string& container_id,
                       DeleteContainerCallback callback) override;
  void OpenTab(const std::string& profile, OpenTabCallback callback) override;
  void SignIn(const std::string& profile) override;
  void SetEnvRules(std::vector<aws_settings::mojom::EnvRulePtr> rules,
                   SetEnvRulesCallback callback) override;

  // aws::AwsProfileService::Observer:
  void OnAwsProfilesChanged() override;

 private:
  aws_settings::mojom::StatePtr BuildState();
  // Replies now, or once ~/.aws/config has loaded.
  void Reply(GetStateCallback callback);

  const raw_ptr<Profile> profile_;
  const raw_ptr<content::WebContents> web_contents_;
  mojo::Receiver<aws_settings::mojom::PageHandler> receiver_;
  std::vector<GetStateCallback> waiting_;
  base::ScopedObservation<aws::AwsProfileService,
                          aws::AwsProfileService::Observer>
      observation_{this};
  base::WeakPtrFactory<AwsSettingsHandler> weak_factory_{this};
};

}  // namespace bhahma

#endif  // BHAHMA_BROWSER_UI_WEBUI_AWS_SETTINGS_AWS_SETTINGS_HANDLER_H_
