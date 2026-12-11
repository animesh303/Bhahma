// Copyright 2026 The Bhahma Authors.

#include "bhahma/browser/ui/webui/palette/palette_ui.h"

#include <utility>

#include "bhahma/browser/ui/webui/palette/palette_handler.h"
#include "bhahma/grit/bhahma_palette_resources.h"
#include "bhahma/grit/bhahma_palette_resources_map.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/webui/theme_source.h"
#include "content/public/browser/url_data_source.h"
#include "content/public/browser/web_ui.h"
#include "content/public/browser/web_ui_data_source.h"
#include "content/public/common/url_constants.h"
#include "ui/webui/webui_util.h"

namespace bhahma {

PaletteUIConfig::PaletteUIConfig()
    : DefaultTopChromeWebUIConfig(content::kChromeUIScheme, kPaletteHost) {}

bool PaletteUIConfig::ShouldAutoResizeHost() {
  // The bubble follows the page height as results come and go.
  return true;
}

PaletteUI::PaletteUI(content::WebUI* web_ui)
    : TopChromeWebUIController(web_ui, /*enable_chrome_send=*/false) {
  // Top-chrome WebUIs may share one profile across all profiles, so nothing
  // profile-specific goes into the data source; the handler looks up the
  // window it was opened from.
  Profile* profile = Profile::FromWebUI(web_ui);
  content::WebUIDataSource* source =
      content::WebUIDataSource::CreateAndAdd(profile, kPaletteHost);
  // chrome://theme/colors.css, so themes and dark mode apply (NAV-R10).
  content::URLDataSource::Add(profile, std::make_unique<ThemeSource>(profile));

  source->AddString("placeholder", "Search tabs, commands, bookmarks, history");
  source->AddString("noResults", "No matches");
  source->AddString("kindTab", "Tab");
  source->AddString("kindCommand", "Command");
  source->AddString("kindBookmark", "Bookmark");
  source->AddString("kindHistory", "History");
  source->AddString("kindSetting", "Settings");
  source->AddString("kindAws", "AWS");
  source->AddString("kindExtension", "Extension");

  webui::SetupWebUIDataSource(source, kBhahmaPaletteResources,
                              IDR_BHAHMA_PALETTE_PALETTE_HTML);
}

PaletteUI::~PaletteUI() = default;

void PaletteUI::BindInterface(
    mojo::PendingReceiver<palette::mojom::PageHandler> receiver) {
  handler_ =
      std::make_unique<palette::PaletteHandler>(this, std::move(receiver));
}

WEB_UI_CONTROLLER_TYPE_IMPL(PaletteUI)

}  // namespace bhahma
