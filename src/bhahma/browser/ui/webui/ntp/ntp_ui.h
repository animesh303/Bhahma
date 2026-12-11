// Copyright 2026 The Bhahma Authors.
//
// chrome://bhahma-ntp, Bhahma's local new tab page (NAV-R7). chrome://newtab
// is rewritten to it by hook patch 0013; an extension that overrides the new
// tab page still wins.

#ifndef BHAHMA_BROWSER_UI_WEBUI_NTP_NTP_UI_H_
#define BHAHMA_BROWSER_UI_WEBUI_NTP_NTP_UI_H_

#include <memory>

#include "bhahma/browser/ui/webui/ntp/ntp.mojom-forward.h"
#include "bhahma/components/url/bhahma_scheme.h"
#include "content/public/browser/webui_config.h"
#include "content/public/common/url_constants.h"
#include "mojo/public/cpp/bindings/pending_receiver.h"
#include "ui/webui/mojo_web_ui_controller.h"

namespace bhahma {

namespace ntp {
class NtpHandler;
}

class NtpUI;

class NtpUIConfig : public content::DefaultWebUIConfig<NtpUI> {
 public:
  NtpUIConfig() : DefaultWebUIConfig(content::kChromeUIScheme, kNtpHost) {}
};

class NtpUI : public ui::MojoWebUIController {
 public:
  explicit NtpUI(content::WebUI* web_ui);
  NtpUI(const NtpUI&) = delete;
  NtpUI& operator=(const NtpUI&) = delete;
  ~NtpUI() override;

  // Registered by hook patch 0008 in the WebUI interface binders.
  void BindInterface(mojo::PendingReceiver<ntp::mojom::PageHandler> receiver);

 private:
  std::unique_ptr<ntp::NtpHandler> handler_;

  WEB_UI_CONTROLLER_TYPE_DECL();
};

}  // namespace bhahma

#endif  // BHAHMA_BROWSER_UI_WEBUI_NTP_NTP_UI_H_
