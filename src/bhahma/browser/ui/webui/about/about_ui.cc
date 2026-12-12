// Copyright 2026 The Bhahma Authors.

#include "bhahma/browser/ui/webui/about/about_ui.h"

#include <memory>
#include <optional>
#include <string>

#include "base/i18n/time_formatting.h"
#include "base/strings/strcat.h"
#include "base/strings/utf_string_conversions.h"
#include "bhahma/browser/update/update_notifier.h"
#include "bhahma/browser/update/update_prefs.h"
#include "bhahma/components/version/bhahma_version.h"
#include "bhahma/grit/bhahma_about_resources.h"
#include "bhahma/grit/bhahma_about_resources_map.h"
#include "chrome/browser/browser_process.h"
#include "chrome/browser/profiles/profile.h"
#include "components/prefs/pref_service.h"
#include "chrome/browser/ui/webui/theme_source.h"
#include "content/public/browser/url_data_source.h"
#include "content/public/browser/web_ui.h"
#include "content/public/browser/web_ui_data_source.h"
#include "ui/webui/webui_util.h"

namespace bhahma {
namespace {

void AddUpdateStrings(content::WebUIDataSource* source) {
  std::string state = "off";
  std::u16string text = u"Update checks are off (bhahma://performance).";
  std::string url;
  std::u16string link;
  PrefService* local_state = g_browser_process->local_state();
  if (local_state->GetBoolean(update::kCheckEnabledPref)) {
    if (local_state->GetString(update::kManifestUrlPref).empty()) {
      state = "unconfigured";
      text = u"This build doesn't check for updates.";
    } else if (update::UpdateNotifier* notifier =
                   update::UpdateNotifier::GetIfExists();
               std::optional<update::Manifest> update =
                   notifier ? notifier->AvailableUpdate() : std::nullopt) {
      state = "available";
      text = base::StrCat({u"Bhahma ", base::UTF8ToUTF16(update->version),
                           u" is available. Updates are never installed "
                           u"automatically."});
      url = update->url.spec();
      link = u"Open the release page";
    } else {
      const base::Time last = local_state->GetTime(update::kLastCheckPref);
      state = "current";
      text = last.is_null()
                 ? u"Bhahma checks for a newer release once a day."
                 : base::StrCat({u"Up to date. Last checked ",
                                 base::TimeFormatShortDateAndTime(last),
                                 u"."});
    }
  }
  source->AddString("updateState", state);
  source->AddString("updateText", text);
  source->AddString("updateUrl", url);
  source->AddString("updateLink", link);
}

}  // namespace

AboutUI::AboutUI(content::WebUI* web_ui) : content::WebUIController(web_ui) {
  // chrome://theme/colors.css, so themes and dark mode apply (NAV-R10).
  content::URLDataSource::Add(Profile::FromWebUI(web_ui),
                              std::make_unique<ThemeSource>(Profile::FromWebUI(web_ui)));
  content::WebUIDataSource* source = content::WebUIDataSource::CreateAndAdd(
      Profile::FromWebUI(web_ui), kAboutHost);

  source->AddString("title", "About Bhahma");
  source->AddString("bhahmaVersion", std::string(BhahmaVersion()));
  source->AddString("chromiumVersion", std::string(ChromiumVersion()));
  source->AddString("note",
                    "Bhahma is built on the open-source Chromium project. "
                    "chrome://version has the full build details.");
  AddUpdateStrings(source);

  webui::SetupWebUIDataSource(source, kBhahmaAboutResources,
                              IDR_BHAHMA_ABOUT_ABOUT_HTML);
}

AboutUI::~AboutUI() = default;

WEB_UI_CONTROLLER_TYPE_IMPL(AboutUI)

}  // namespace bhahma
