// Copyright 2026 The Bhahma Authors.
//
// chrome://bhahma-palette, the Ctrl+K command palette (NAV-R5). A top-chrome
// WebUI shown in a bubble by PaletteController; it is not meant to be opened
// as a tab.

#ifndef BHAHMA_BROWSER_UI_WEBUI_PALETTE_PALETTE_UI_H_
#define BHAHMA_BROWSER_UI_WEBUI_PALETTE_PALETTE_UI_H_

#include <memory>
#include <string_view>

#include "bhahma/browser/ui/webui/palette/palette.mojom-forward.h"
#include "chrome/browser/ui/webui/top_chrome/top_chrome_web_ui_controller.h"
#include "chrome/browser/ui/webui/top_chrome/top_chrome_webui_config.h"
#include "mojo/public/cpp/bindings/pending_receiver.h"

namespace bhahma {

inline constexpr char kPaletteHost[] = "bhahma-palette";
inline constexpr char kPaletteURL[] = "chrome://bhahma-palette/";

namespace palette {
class PaletteHandler;
}

class PaletteUI;

class PaletteUIConfig : public DefaultTopChromeWebUIConfig<PaletteUI> {
 public:
  PaletteUIConfig();
  bool ShouldAutoResizeHost() override;
};

class PaletteUI : public TopChromeWebUIController {
 public:
  explicit PaletteUI(content::WebUI* web_ui);
  PaletteUI(const PaletteUI&) = delete;
  PaletteUI& operator=(const PaletteUI&) = delete;
  ~PaletteUI() override;

  // Registered by hook patch 0012 in the WebUI interface binders.
  void BindInterface(
      mojo::PendingReceiver<palette::mojom::PageHandler> receiver);

  palette::PaletteHandler* handler_for_testing() { return handler_.get(); }

  static constexpr std::string_view GetWebUIName() { return "BhahmaPalette"; }

 private:
  std::unique_ptr<palette::PaletteHandler> handler_;

  WEB_UI_CONTROLLER_TYPE_DECL();
};

}  // namespace bhahma

#endif  // BHAHMA_BROWSER_UI_WEBUI_PALETTE_PALETTE_UI_H_
