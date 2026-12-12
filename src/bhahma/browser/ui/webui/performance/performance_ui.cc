// Copyright 2026 The Bhahma Authors.

#include "bhahma/browser/ui/webui/performance/performance_ui.h"

#include <memory>

#include "bhahma/browser/ui/webui/performance/performance_handler.h"
#include "bhahma/grit/bhahma_performance_resources.h"
#include "bhahma/grit/bhahma_performance_resources_map.h"
#include "chrome/browser/browser_process.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/webui/theme_source.h"
#include "content/public/browser/url_data_source.h"
#include "content/public/browser/web_ui.h"
#include "content/public/browser/web_ui_data_source.h"
#include "ui/webui/webui_util.h"

namespace bhahma {

PerformanceUI::PerformanceUI(content::WebUI* web_ui)
    : ui::MojoWebUIController(web_ui) {
  // chrome://theme/colors.css, so themes and dark mode apply (NAV-R10).
  content::URLDataSource::Add(Profile::FromWebUI(web_ui),
                              std::make_unique<ThemeSource>(Profile::FromWebUI(web_ui)));
  content::WebUIDataSource* source = content::WebUIDataSource::CreateAndAdd(
      Profile::FromWebUI(web_ui), kPerformanceHost);

  // English only for now; these move to a .grd with the rest of Bhahma's UI
  // strings when the UI is localized.
  source->AddString("title", "Performance");
  source->AddString("intro",
                    "Bhahma keeps features that cost memory, CPU or network "
                    "off until you need them. Switch on what you use.");
  source->AddString("savingHeading", "Saving resources");
  source->AddString("optionalHeading", "Optional features");
  source->AddString("bhahmaDefault", "Bhahma default");
  source->AddString("changed", "Changed");
  source->AddString("managed", "Managed by your organization");
  source->AddString("overridden", "Set by chrome://flags or the command line");
  source->AddString("restartNeeded", "Applies after restart");
  source->AddString("restartBanner",
                    "Some changes apply after Bhahma restarts.");
  source->AddString("restartButton", "Restart");
  source->AddString("resetButton", "Reset all to Bhahma defaults");

  webui::SetupWebUIDataSource(source, kBhahmaPerformanceResources,
                              IDR_BHAHMA_PERFORMANCE_PERFORMANCE_HTML);
}

PerformanceUI::~PerformanceUI() = default;

void PerformanceUI::BindInterface(
    mojo::PendingReceiver<performance::mojom::PageHandler> receiver) {
  // A reload binds again; the old handler's pipe is already closed.
  handler_ = std::make_unique<PerformanceHandler>(
      Profile::FromWebUI(web_ui())->GetPrefs(),
      g_browser_process->local_state(), std::move(receiver));
}

WEB_UI_CONTROLLER_TYPE_IMPL(PerformanceUI)

}  // namespace bhahma
