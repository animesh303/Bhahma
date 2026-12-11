// Copyright 2026 The Bhahma Authors.
//
// Shows the Ctrl+K command palette (NAV-R5) for one browser window: a WebUI
// bubble (chrome://bhahma-palette) at the top centre of the window. The WebUI
// is created on the first Ctrl+K and kept for the next one, so a window that
// never uses the palette pays nothing.

#ifndef BHAHMA_BROWSER_UI_VIEWS_PALETTE_PALETTE_CONTROLLER_H_
#define BHAHMA_BROWSER_UI_VIEWS_PALETTE_PALETTE_CONTROLLER_H_

#include <memory>

#include "base/callback_list.h"
#include "base/memory/raw_ptr.h"

class BrowserWindowInterface;
class WebUIBubbleManager;

namespace views {
class Widget;
}

namespace bhahma::palette {

// The command-palette command (IDC_BHAHMA_COMMAND_PALETTE, Ctrl+K), called by
// hook patch 0012. Returns false while the user is typing in the location bar,
// so the caller keeps Chromium's Ctrl+K behaviour there (search for the text).
bool HandleCommandPaletteCommand(BrowserWindowInterface* browser);

class PaletteController {
 public:
  // The window's controller, created on first use and destroyed with the
  // window.
  static PaletteController* GetOrCreate(BrowserWindowInterface* browser);

  PaletteController(const PaletteController&) = delete;
  PaletteController& operator=(const PaletteController&) = delete;
  ~PaletteController();

  // Shows the palette, or closes it if it is open.
  void Toggle();
  void Show();
  void Close();

  // The bubble widget while the palette is open, else null.
  views::Widget* GetBubbleWidget() const;
  WebUIBubbleManager* bubble_manager_for_testing() {
    return bubble_manager_.get();
  }

 private:
  explicit PaletteController(BrowserWindowInterface* browser);

  raw_ptr<BrowserWindowInterface> browser_;
  std::unique_ptr<WebUIBubbleManager> bubble_manager_;
  base::CallbackListSubscription browser_did_close_subscription_;
};

}  // namespace bhahma::palette

#endif  // BHAHMA_BROWSER_UI_VIEWS_PALETTE_PALETTE_CONTROLLER_H_
