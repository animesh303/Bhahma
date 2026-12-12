// Copyright 2026 The Bhahma Authors.

#include "bhahma/browser/ui/webui/import/import_ui.h"

#include <memory>
#include <utility>

#include "bhahma/browser/ui/webui/import/import_handler.h"
#include "bhahma/grit/bhahma_import_resources.h"
#include "bhahma/grit/bhahma_import_resources_map.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/webui/theme_source.h"
#include "content/public/browser/url_data_source.h"
#include "content/public/browser/web_ui.h"
#include "content/public/browser/web_ui_data_source.h"
#include "ui/webui/webui_util.h"

namespace bhahma {

ImportUI::ImportUI(content::WebUI* web_ui) : ui::MojoWebUIController(web_ui) {
  // chrome://theme/colors.css, so themes and dark mode apply (NAV-R10).
  content::URLDataSource::Add(Profile::FromWebUI(web_ui),
                              std::make_unique<ThemeSource>(Profile::FromWebUI(web_ui)));
  content::WebUIDataSource* source = content::WebUIDataSource::CreateAndAdd(
      Profile::FromWebUI(web_ui), kImportHost);

  // English only for now, like the other Bhahma pages.
  source->AddString("title", "Import from Google Chrome");
  source->AddString("intro",
                    "Copy bookmarks, history and search engines from a Chrome "
                    "profile on this computer. Chrome's files are only read, "
                    "never changed.");
  source->AddString("profileLabel", "Chrome profile");
  source->AddString("noChrome", "No Chrome profile was found in");
  source->AddString("bookmarks", "Bookmarks");
  source->AddString("history", "History");
  source->AddString("searchEngines", "Search engines you added");
  source->AddString("import", "Import");
  source->AddString("importing", "Importing…");
  source->AddString("imported", "Imported");
  source->AddString("bookmarksCount", "bookmarks");
  source->AddString("historyCount", "history entries");
  source->AddString("enginesCount", "search engines");
  source->AddString("bookmarksWhere",
                    "Bookmarks are in Other bookmarks › Imported from "
                    "Chrome.");
  source->AddString("extensionsHeading", "Extensions");
  source->AddString("extensionsIntro",
                    "Extensions aren't copied. Install the ones you want "
                    "from the Chrome Web Store:");
  source->AddString("noExtensions", "This profile has no extensions.");
  source->AddString("install", "Open in Web Store");
  source->AddString("passwordsHeading", "Passwords");
  source->AddString(
      "passwordsText",
      "Chrome encrypts saved passwords so that only Chrome can read them, so "
      "they can't be imported directly. To move them: in Chrome, open "
      "Google Password Manager › Settings › Export passwords to "
      "save a CSV file. Then use Import passwords here and choose that file. "
      "Delete the CSV file afterwards: it holds your passwords as plain "
      "text.");
  source->AddString("passwordsButton", "Import passwords from a CSV file");

  webui::SetupWebUIDataSource(source, kBhahmaImportResources,
                              IDR_BHAHMA_IMPORT_IMPORT_HTML);
}

ImportUI::~ImportUI() = default;

void ImportUI::BindInterface(
    mojo::PendingReceiver<import_page::mojom::PageHandler> receiver) {
  handler_ = std::make_unique<import_page::ImportHandler>(
      web_ui()->GetWebContents(), std::move(receiver));
}

WEB_UI_CONTROLLER_TYPE_IMPL(ImportUI)

}  // namespace bhahma
