// Copyright 2026 The Bhahma Authors.

#include "bhahma/browser/ui/webui/aws_panel/aws_panel_ui.h"

#include <utility>

#include "bhahma/browser/aws/aws_mode.h"
#include "bhahma/browser/ui/webui/aws_panel/aws_panel_handler.h"
#include "bhahma/grit/bhahma_aws_panel_resources.h"
#include "bhahma/grit/bhahma_aws_panel_resources_map.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/webui/theme_source.h"
#include "content/public/browser/url_data_source.h"
#include "content/public/browser/web_ui.h"
#include "content/public/browser/web_ui_data_source.h"
#include "content/public/common/url_constants.h"
#include "ui/webui/webui_util.h"

namespace bhahma {
namespace {
int g_instance_count = 0;
AwsPanelUI* g_latest = nullptr;
}  // namespace

AwsPanelUIConfig::AwsPanelUIConfig()
    : DefaultTopChromeWebUIConfig(content::kChromeUIScheme, kAwsPanelHost) {}

bool AwsPanelUIConfig::IsWebUIEnabled(
    content::BrowserContext* browser_context) {
  Profile* profile = Profile::FromBrowserContext(browser_context);
  return profile && aws::IsAwsModeEnabled(*profile->GetPrefs());
}

AwsPanelUI::AwsPanelUI(content::WebUI* web_ui)
    : TopChromeWebUIController(web_ui, /*enable_chrome_send=*/false) {
  ++g_instance_count;
  g_latest = this;
  Profile* profile = Profile::FromWebUI(web_ui);
  content::WebUIDataSource* source =
      content::WebUIDataSource::CreateAndAdd(profile, kAwsPanelHost);
  // chrome://theme/colors.css, so themes and dark mode apply (NAV-R10).
  content::URLDataSource::Add(profile, std::make_unique<ThemeSource>(profile));

  source->AddString("title", "AWS");
  source->AddString("tabLogs", "Logs");
  source->AddString("tabCli", "CLI");
  source->AddString("tabCost", "Cost");
  source->AddString("profileLabel", "Profile");
  source->AddString("regionLabel", "Region");
  source->AddString("defaultProfile", "CLI default");
  source->AddString("profileRegion", "Profile's region");
  source->AddString("checking", "Looking for the AWS CLI…");
  source->AddString("noCliHeading", "AWS CLI v2 is needed");
  source->AddString("noCliText",
                    "The AWS panel runs the AWS CLI v2 on this computer. "
                    "Install it, make sure aws is on PATH, then check again.");
  source->AddString("tooOldText",
                    "The AWS CLI found is older than version 2. Install "
                    "AWS CLI v2, then check again.");
  source->AddString("installUrl",
                    "https://docs.aws.amazon.com/cli/latest/userguide/"
                    "getting-started-install.html");
  source->AddString("installLink", "How to install AWS CLI v2");
  source->AddString("recheck", "Check again");
  source->AddString("cliPlaceholder", "aws s3 ls");
  source->AddString("run", "Run");
  source->AddString("cancel", "Cancel");
  source->AddString("clear", "Clear");
  source->AddString("history", "History");
  source->AddString("truncated",
                    "Output was cut off at 5 MB; the rest was dropped.");
  source->AddString("clipped",
                    "Showing the last 1 MB of output; earlier lines are "
                    "hidden.");
  source->AddString("exitCode", "Exited with code");
  source->AddString("cancelled", "Cancelled");
  source->AddString("timedOut", "Timed out");
  source->AddString("confirmHeading", "Run a changing command in production?");
  source->AddString("confirmText",
                    "This command can change resources in a production "
                    "account. Type the account ID to run it.");
  source->AddString("confirmRun", "Run in production");
  source->AddString("logGroupLabel", "Log group");
  source->AddString("filterLabel", "Filter pattern");
  source->AddString("sinceLabel", "Since");
  source->AddString("start", "Start");
  source->AddString("stop", "Stop");
  source->AddString("pause", "Pause");
  source->AddString("resume", "Resume");
  source->AddString("monthToDate", "Month to date");
  source->AddString("forecast", "Forecast for the month");
  source->AddString("topServices", "Top services");
  source->AddString("refresh", "Refresh");
  source->AddString("refreshNote",
                    "Each refresh calls the Cost Explorer API, which AWS "
                    "bills per request.");
  source->AddString("fetchedAt", "Updated");
  source->AddString("cached", "(cached)");

  webui::SetupWebUIDataSource(source, kBhahmaAwsPanelResources,
                              IDR_BHAHMA_AWS_PANEL_AWS_PANEL_HTML);
}

AwsPanelUI::~AwsPanelUI() {
  --g_instance_count;
  if (g_latest == this) {
    g_latest = nullptr;
  }
}

// static
AwsPanelUI* AwsPanelUI::GetLatestForTesting() {
  return g_latest;
}

// static
int AwsPanelUI::instance_count_for_testing() {
  return g_instance_count;
}

void AwsPanelUI::BindInterface(
    mojo::PendingReceiver<aws_panel::mojom::PageHandler> receiver) {
  handler_ = std::make_unique<aws_panel::AwsPanelHandler>(
      this, web_ui()->GetWebContents(), std::move(receiver));
}

WEB_UI_CONTROLLER_TYPE_IMPL(AwsPanelUI)

}  // namespace bhahma
