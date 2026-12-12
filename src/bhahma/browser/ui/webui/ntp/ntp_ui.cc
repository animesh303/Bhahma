// Copyright 2026 The Bhahma Authors.

#include "bhahma/browser/ui/webui/ntp/ntp_ui.h"

#include <string>
#include <utility>

#include "bhahma/browser/ui/webui/ntp/ntp_handler.h"
#include "bhahma/grit/bhahma_ntp_resources.h"
#include "bhahma/grit/bhahma_ntp_resources_map.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/webui/favicon_source.h"
#include "chrome/browser/themes/theme_properties.h"
#include "chrome/browser/themes/theme_service.h"
#include "chrome/browser/themes/theme_service_factory.h"
#include "chrome/browser/ui/webui/theme_source.h"
#include "chrome/grit/theme_resources.h"
#include "components/favicon_base/favicon_url_parser.h"
#include "content/public/browser/url_data_source.h"
#include "content/public/browser/web_ui.h"
#include "content/public/browser/web_ui_data_source.h"
#include "ui/webui/webui_util.h"

namespace bhahma {
namespace {

// A theme's new tab page image (NAV-R10), as upstream's new tab page shows
// it: the URL (empty without one), CSS background-repeat and -position.
void AddThemeImage(Profile* profile, content::WebUIDataSource* source) {
  std::string url;
  std::string repeat = "no-repeat";
  std::string position = "center center";
  const ui::ThemeProvider& theme =
      ThemeService::GetThemeProviderForProfile(profile);
  if (theme.HasCustomImage(IDR_THEME_NTP_BACKGROUND)) {
    // The theme id makes the URL change, and the image reload, with the theme.
    url = "chrome://theme/IDR_THEME_NTP_BACKGROUND?" +
          ThemeServiceFactory::GetForProfile(profile)->GetThemeID();
    switch (theme.GetDisplayProperty(ThemeProperties::NTP_BACKGROUND_TILING)) {
      case ThemeProperties::REPEAT_X:
        repeat = "repeat-x";
        break;
      case ThemeProperties::REPEAT_Y:
        repeat = "repeat-y";
        break;
      case ThemeProperties::REPEAT:
        repeat = "repeat";
        break;
      default:
        break;
    }
    const int align =
        theme.GetDisplayProperty(ThemeProperties::NTP_BACKGROUND_ALIGNMENT);
    const char* x = (align & ThemeProperties::ALIGN_LEFT)    ? "left"
                    : (align & ThemeProperties::ALIGN_RIGHT) ? "right"
                                                             : "center";
    const char* y = (align & ThemeProperties::ALIGN_TOP)      ? "top"
                    : (align & ThemeProperties::ALIGN_BOTTOM) ? "bottom"
                                                              : "center";
    position = std::string(x) + " " + y;
  }
  source->AddString("themeImage", url);
  source->AddString("themeImageRepeat", repeat);
  source->AddString("themeImagePosition", position);
}

}  // namespace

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
  AddThemeImage(profile, source);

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
