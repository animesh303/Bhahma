// Copyright 2026 The Bhahma Authors.

#include "bhahma/browser/ui/webui/arn/arn_ui.h"

#include "base/functional/bind.h"
#include "base/memory/ref_counted_memory.h"
#include "base/strings/escape.h"
#include "base/strings/utf_string_conversions.h"
#include "bhahma/browser/autocomplete/aws_suggestions.h"
#include "bhahma/browser/aws/aws_mode.h"
#include "chrome/browser/profiles/profile.h"
#include "components/prefs/pref_service.h"
#include "content/public/browser/web_contents.h"
#include "content/public/browser/web_ui.h"
#include "content/public/browser/web_ui_data_source.h"
#include "net/base/url_util.h"
#include "services/network/public/mojom/content_security_policy.mojom.h"
#include "url/gurl.h"

namespace bhahma {
namespace {

std::string Page(const std::string& head, const std::string& body) {
  return "<!doctype html><html><head><meta charset=\"utf-8\">"
         "<title>AWS ARN</title>" +
         head +
         "<style>body{font:14px system-ui,sans-serif;margin:48px;"
         "color-scheme:light dark}</style></head><body>" +
         body + "</body></html>";
}

}  // namespace

// static
std::string ArnUI::PageForPath(const std::string& path, bool aws_mode) {
  if (!aws_mode) {
    return Page("", "<p>Turn on AWS mode in bhahma://performance to open ARNs "
                    "in the AWS console.</p>");
  }
  std::string arn;
  // The path is everything after the host: "?arn=...".
  GURL url(std::string(kArnURL) + (path.starts_with("?") ? path : ""));
  if (!net::GetValueForKeyInQuery(url, "arn", &arn)) {
    return Page("", "<p>No ARN given.</p>");
  }
  std::optional<aws::ArnSuggestion> suggestion =
      aws::SuggestForArn(base::UTF8ToUTF16(arn));
  if (!suggestion) {
    return Page("", "<p>Not an AWS ARN: " + base::EscapeForHTML(arn) + "</p>");
  }
  const std::string target = base::EscapeForHTML(suggestion->url.spec());
  return Page("<meta http-equiv=\"refresh\" content=\"0;url=" + target + "\">",
              "<p>Opening <a href=\"" + target + "\">" +
                  base::EscapeForHTML(base::UTF16ToUTF8(suggestion->title)) +
                  "</a>&hellip;</p>");
}

ArnUI::ArnUI(content::WebUI* web_ui) : content::WebUIController(web_ui) {
  Profile* profile = Profile::FromWebUI(web_ui);
  content::WebUIDataSource* source =
      content::WebUIDataSource::CreateAndAdd(profile, kArnHost);
  // No script runs on this page.
  source->OverrideContentSecurityPolicy(
      network::mojom::CSPDirectiveName::ScriptSrc, "script-src 'none';");
  source->SetRequestFilter(
      base::BindRepeating([](const std::string&) { return true; }),
      base::BindRepeating(
          [](base::WeakPtr<Profile> profile, const std::string& path,
             content::WebUIDataSource::GotDataCallback callback) {
            const bool aws_mode =
                profile && aws::IsAwsModeEnabled(*profile->GetPrefs());
            std::move(callback).Run(base::MakeRefCounted<base::RefCountedString>(
                PageForPath(path, aws_mode)));
          },
          profile->GetWeakPtr()));
}

ArnUI::~ArnUI() = default;

WEB_UI_CONTROLLER_TYPE_IMPL(ArnUI)

}  // namespace bhahma
