// Copyright 2026 The Bhahma Authors.
//
// bhahma://settings/aws (CONT-R7, GUARD-R1, GUARD-R3 AC2): the AWS
// profiles and their containers (colour, clear, delete, open, sign in), the
// environment rules and the console guard's local diagnostics. Served as
// chrome://bhahma-settings/aws; hook patch 0008 registers it.

#ifndef BHAHMA_BROWSER_UI_WEBUI_AWS_SETTINGS_AWS_SETTINGS_UI_H_
#define BHAHMA_BROWSER_UI_WEBUI_AWS_SETTINGS_AWS_SETTINGS_UI_H_

#include <memory>

#include "bhahma/browser/ui/webui/aws_settings/aws_settings.mojom-forward.h"
#include "bhahma/components/url/bhahma_scheme.h"
#include "content/public/browser/webui_config.h"
#include "content/public/common/url_constants.h"
#include "mojo/public/cpp/bindings/pending_receiver.h"
#include "ui/webui/mojo_web_ui_controller.h"

namespace bhahma {

class AwsSettingsHandler;
class AwsSettingsUI;

class AwsSettingsUIConfig : public content::DefaultWebUIConfig<AwsSettingsUI> {
 public:
  AwsSettingsUIConfig()
      : DefaultWebUIConfig(content::kChromeUIScheme, kSettingsHost) {}
};

class AwsSettingsUI : public ui::MojoWebUIController {
 public:
  explicit AwsSettingsUI(content::WebUI* web_ui);
  AwsSettingsUI(const AwsSettingsUI&) = delete;
  AwsSettingsUI& operator=(const AwsSettingsUI&) = delete;
  ~AwsSettingsUI() override;

  // Registered by hook patch 0008 in the WebUI interface binders.
  void BindInterface(
      mojo::PendingReceiver<aws_settings::mojom::PageHandler> receiver);

 private:
  std::unique_ptr<AwsSettingsHandler> handler_;

  WEB_UI_CONTROLLER_TYPE_DECL();
};

}  // namespace bhahma

#endif  // BHAHMA_BROWSER_UI_WEBUI_AWS_SETTINGS_AWS_SETTINGS_UI_H_
