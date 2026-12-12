// Copyright 2026 The Bhahma Authors.
//
// chrome://bhahma-aws-panel, the AWS side panel (PANEL-R1): Logs, CLI and
// Cost tabs. A top-chrome WebUI hosted by the side panel entry that
// //bhahma/browser/ui/views/side_panel registers in AWS mode. Hook patch 0008
// registers the config and the Mojo binder.

#ifndef BHAHMA_BROWSER_UI_WEBUI_AWS_PANEL_AWS_PANEL_UI_H_
#define BHAHMA_BROWSER_UI_WEBUI_AWS_PANEL_AWS_PANEL_UI_H_

#include <memory>
#include <string_view>

#include "bhahma/browser/ui/webui/aws_panel/aws_panel.mojom-forward.h"
#include "chrome/browser/ui/webui/top_chrome/top_chrome_web_ui_controller.h"
#include "chrome/browser/ui/webui/top_chrome/top_chrome_webui_config.h"
#include "mojo/public/cpp/bindings/pending_receiver.h"

namespace bhahma {

inline constexpr char kAwsPanelHost[] = "bhahma-aws-panel";
inline constexpr char kAwsPanelURL[] = "chrome://bhahma-aws-panel/";

namespace aws_panel {
class AwsPanelHandler;
}

class AwsPanelUI;

class AwsPanelUIConfig : public DefaultTopChromeWebUIConfig<AwsPanelUI> {
 public:
  AwsPanelUIConfig();
  // Only in AWS mode (PANEL-R1).
  bool IsWebUIEnabled(content::BrowserContext* browser_context) override;
};

class AwsPanelUI : public TopChromeWebUIController {
 public:
  explicit AwsPanelUI(content::WebUI* web_ui);
  AwsPanelUI(const AwsPanelUI&) = delete;
  AwsPanelUI& operator=(const AwsPanelUI&) = delete;
  ~AwsPanelUI() override;

  // Registered by hook patch 0008 in the WebUI interface binders.
  void BindInterface(
      mojo::PendingReceiver<aws_panel::mojom::PageHandler> receiver);

  aws_panel::AwsPanelHandler* handler_for_testing() { return handler_.get(); }

  // Live panels, for tests (PANEL-R1 AC1: none before the panel opens).
  static int instance_count_for_testing();
  // The most recently created live panel, or null.
  static AwsPanelUI* GetLatestForTesting();

  static constexpr std::string_view GetWebUIName() { return "BhahmaAwsPanel"; }

 private:
  std::unique_ptr<aws_panel::AwsPanelHandler> handler_;

  WEB_UI_CONTROLLER_TYPE_DECL();
};

}  // namespace bhahma

#endif  // BHAHMA_BROWSER_UI_WEBUI_AWS_PANEL_AWS_PANEL_UI_H_
