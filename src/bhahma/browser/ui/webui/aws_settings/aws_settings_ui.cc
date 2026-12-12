// Copyright 2026 The Bhahma Authors.

#include "bhahma/browser/ui/webui/aws_settings/aws_settings_ui.h"

#include <memory>

#include "bhahma/browser/ui/webui/aws_settings/aws_settings_handler.h"
#include "bhahma/grit/bhahma_aws_settings_resources.h"
#include "bhahma/grit/bhahma_aws_settings_resources_map.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/webui/theme_source.h"
#include "content/public/browser/url_data_source.h"
#include "content/public/browser/web_ui.h"
#include "content/public/browser/web_ui_data_source.h"
#include "ui/webui/webui_util.h"

namespace bhahma {

AwsSettingsUI::AwsSettingsUI(content::WebUI* web_ui)
    : ui::MojoWebUIController(web_ui) {
  // chrome://theme/colors.css, so themes and dark mode apply (NAV-R10).
  content::URLDataSource::Add(Profile::FromWebUI(web_ui),
                              std::make_unique<ThemeSource>(Profile::FromWebUI(web_ui)));
  content::WebUIDataSource* source = content::WebUIDataSource::CreateAndAdd(
      Profile::FromWebUI(web_ui), kSettingsHost);

  // English only for now, like bhahma://performance.
  source->AddString("title", "AWS");
  source->AddString("intro",
                    "Profiles from your AWS CLI config, each with its own "
                    "container: separate cookies and storage, so several "
                    "accounts stay signed in at once.");
  source->AddString("offHeading", "AWS mode is off");
  source->AddString("offText",
                    "Turn on AWS mode in bhahma://performance to use "
                    "containers.");
  source->AddString("profilesHeading", "Profiles and containers");
  source->AddString("noProfiles", "No profiles in the AWS CLI config.");
  source->AddString("signIn", "Sign in");
  source->AddString("openTab", "Open tab");
  source->AddString("clearData", "Sign out (clear data)");
  source->AddString("deleteContainer", "Delete container");
  source->AddString("colorLabel", "Colour");
  source->AddString("nameLabel", "Tab name");
  source->AddString("autoColor", "Automatic");
  source->AddString("noContainer", "No container yet");
  source->AddString("staticKeys", "Static keys: console sign-in not supported");
  source->AddString("confirmDelete",
                    "Delete this container? Its tabs close, and its cookies "
                    "and storage are removed.");
  source->AddString("orphansHeading", "Containers without a profile");
  source->AddString("rulesHeading", "Environment rules");
  source->AddString("rulesIntro",
                    "Profiles whose name or account ID matches a pattern get "
                    "that environment, unless the profile sets bhahma_env. "
                    "Prod tints the window red and guards destructive console "
                    "actions.");
  source->AddString("addRule", "Add rule");
  source->AddString("removeRule", "Remove");
  source->AddString("saveRules", "Save rules");
  source->AddString("invalidPattern", "Not a valid pattern");
  source->AddString("diagnosticsHeading", "Console guard diagnostics");
  source->AddString("noDiagnostics", "Nothing to report.");

  webui::SetupWebUIDataSource(source, kBhahmaAwsSettingsResources,
                              IDR_BHAHMA_AWS_SETTINGS_AWS_SETTINGS_HTML);
}

AwsSettingsUI::~AwsSettingsUI() = default;

void AwsSettingsUI::BindInterface(
    mojo::PendingReceiver<aws_settings::mojom::PageHandler> receiver) {
  handler_ = std::make_unique<AwsSettingsHandler>(
      Profile::FromWebUI(web_ui()), web_ui()->GetWebContents(),
      std::move(receiver));
}

WEB_UI_CONTROLLER_TYPE_IMPL(AwsSettingsUI)

}  // namespace bhahma
