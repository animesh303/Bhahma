// Copyright 2026 The Bhahma Authors.
//
// chrome://bhahma-arn/?arn=ARN: turns an ARN into its AWS console URL in C++
// (PAL-R2) and redirects there. The ARN links extension opens ARNs through it,
// so the ARN -> URL rules exist once. With AWS mode off, or for anything that
// is not an ARN, it shows a short message and goes nowhere.

#ifndef BHAHMA_BROWSER_UI_WEBUI_ARN_ARN_UI_H_
#define BHAHMA_BROWSER_UI_WEBUI_ARN_ARN_UI_H_

#include <string>

#include "bhahma/components/url/bhahma_scheme.h"
#include "content/public/browser/web_ui_controller.h"
#include "content/public/browser/webui_config.h"
#include "content/public/common/url_constants.h"

namespace bhahma {

class ArnUI;

class ArnUIConfig : public content::DefaultWebUIConfig<ArnUI> {
 public:
  ArnUIConfig() : DefaultWebUIConfig(content::kChromeUIScheme, kArnHost) {}
};

class ArnUI : public content::WebUIController {
 public:
  explicit ArnUI(content::WebUI* web_ui);
  ArnUI(const ArnUI&) = delete;
  ArnUI& operator=(const ArnUI&) = delete;
  ~ArnUI() override;

  // The page for a request path such as "?arn=...". Exposed for tests.
  static std::string PageForPath(const std::string& path, bool aws_mode);

  WEB_UI_CONTROLLER_TYPE_DECL();
};

}  // namespace bhahma

#endif  // BHAHMA_BROWSER_UI_WEBUI_ARN_ARN_UI_H_
