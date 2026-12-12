// Copyright 2026 The Bhahma Authors.
//
// bhahma://about (PKG-R3): Bhahma's version, the Chromium tag it is built on,
// and the update notifier's state (PKG-R5). Served as chrome://bhahma-about;
// hook patch 0008 registers it.

#ifndef BHAHMA_BROWSER_UI_WEBUI_ABOUT_ABOUT_UI_H_
#define BHAHMA_BROWSER_UI_WEBUI_ABOUT_ABOUT_UI_H_

#include "bhahma/components/url/bhahma_scheme.h"
#include "content/public/browser/web_ui_controller.h"
#include "content/public/browser/webui_config.h"
#include "content/public/common/url_constants.h"

namespace bhahma {

class AboutUI;

class AboutUIConfig : public content::DefaultWebUIConfig<AboutUI> {
 public:
  AboutUIConfig() : DefaultWebUIConfig(content::kChromeUIScheme, kAboutHost) {}
};

class AboutUI : public content::WebUIController {
 public:
  explicit AboutUI(content::WebUI* web_ui);
  AboutUI(const AboutUI&) = delete;
  AboutUI& operator=(const AboutUI&) = delete;
  ~AboutUI() override;

 private:
  WEB_UI_CONTROLLER_TYPE_DECL();
};

}  // namespace bhahma

#endif  // BHAHMA_BROWSER_UI_WEBUI_ABOUT_ABOUT_UI_H_
