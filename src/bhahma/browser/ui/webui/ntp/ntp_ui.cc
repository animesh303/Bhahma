// Copyright 2026 The Bhahma Authors.

#include "bhahma/browser/ui/webui/ntp/ntp_ui.h"

#include <utility>

#include "bhahma/browser/ui/webui/ntp/ntp_handler.h"
#include "bhahma/grit/bhahma_ntp_resources.h"
#include "bhahma/grit/bhahma_ntp_resources_map.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/webui/favicon_source.h"
#include "chrome/browser/ui/webui/theme_source.h"
#include "components/favicon_base/favicon_url_parser.h"
#include "content/public/browser/url_data_source.h"
#include "content/public/browser/web_ui.h"
#include "content/public/browser/web_ui_data_source.h"
#include "ui/webui/webui_util.h"

namespace bhahma {

NtpUI::NtpUI(content::WebUI* web_ui) : ui::MojoWebUIController(web_ui) {
  Profile* profile = Profile::FromWebUI(web_ui);
  content::WebUIDataSource* source =
      content::WebUIDataSource::CreateAndAdd(profile, kNtpHost);
  // chrome://theme (colours and the theme's NTP background, NAV-R10) and
  // chrome://favicon2 (favicons from the local favicon database).
  content::URLDataSource::Add(profile, std::make_unique<ThemeSource>(profile));
  content::URLDataSource::Add(
      profile, std::make_unique<FaviconSource>(
                   profile, chrome::FaviconUrlFormat::kFavicon2));

  // English only for now, like the rest of Bhahma's UI strings.
  source->AddString("title", "New Tab");
  source->AddString("shortcutsHeading", "Shortcuts");
  source->AddString("closedHeading", "Recently closed");
  source->AddString("noShortcuts",
                    "Sites you visit often will show up here.");
  source->AddString("tabsSuffix", "tabs");

  webui::SetupWebUIDataSource(source, kBhahmaNtpResources,
                              IDR_BHAHMA_NTP_NTP_HTML);
}

NtpUI::~NtpUI() = default;

void NtpUI::BindInterface(
    mojo::PendingReceiver<ntp::mojom::PageHandler> receiver) {
  handler_ = std::make_unique<ntp::NtpHandler>(
      Profile::FromWebUI(web_ui()), web_ui()->GetWebContents(),
      std::move(receiver));
}

WEB_UI_CONTROLLER_TYPE_IMPL(NtpUI)

}  // namespace bhahma
