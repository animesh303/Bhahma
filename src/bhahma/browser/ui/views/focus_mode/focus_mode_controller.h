// Copyright 2026 The Bhahma Authors.
//
// Focus mode (NAV-R4): Ctrl+Shift+F hides the toolbar and the tab rail of one
// window. Touching the top or left edge with the pointer, or moving keyboard
// focus into the toolbar (Ctrl+L, for example), shows them again until the
// pointer and focus leave. The state is per window and not saved.
//
// Hiding goes through WindowFeatureController (hook patch 0014), the same way
// fullscreen hides the toolbar and tab strip, so the rest of the browser lays
// out as it does in fullscreen.

#ifndef BHAHMA_BROWSER_UI_VIEWS_FOCUS_MODE_FOCUS_MODE_CONTROLLER_H_
#define BHAHMA_BROWSER_UI_VIEWS_FOCUS_MODE_FOCUS_MODE_CONTROLLER_H_

#include <memory>

#include "base/callback_list.h"
#include "base/memory/raw_ptr.h"
#include "ui/events/event_observer.h"
#include "ui/views/focus/focus_manager.h"

class BrowserView;
class BrowserWindowInterface;

namespace views {
class EventMonitor;
}

namespace bhahma::focus_mode {

// The Focus mode command (IDC_BHAHMA_FOCUS_MODE, Ctrl+Shift+F), called by hook
// patch 0012.
void ToggleFocusMode(BrowserWindowInterface* browser);

class FocusModeController : public ui::EventObserver,
                            public views::FocusChangeListener {
 public:
  // The window's controller, created on first use and destroyed with the
  // window. Get() returns null if Focus mode was never used in the window.
  static FocusModeController* GetOrCreate(BrowserWindowInterface* browser);
  static FocusModeController* Get(BrowserWindowInterface* browser);

  FocusModeController(const FocusModeController&) = delete;
  FocusModeController& operator=(const FocusModeController&) = delete;
  ~FocusModeController() override;

  void Toggle();
  bool enabled() const { return enabled_; }
  // Whether the toolbar and rail are hidden right now.
  bool hidden() const { return hidden_; }

  // ui::EventObserver:
  void OnEvent(const ui::Event& event) override;

  // views::FocusChangeListener:
  void OnWillChangeFocus(views::View* focused_before,
                         views::View* focused_now) override {}
  void OnDidChangeFocus(views::View* focused_before,
                        views::View* focused_now) override;

 private:
  explicit FocusModeController(BrowserWindowInterface* browser);

  BrowserView* browser_view();
  void SetHidden(bool hidden);
  // Reveals or hides for the current pointer position and focus.
  void Update();
  bool FocusInChrome();

  raw_ptr<BrowserWindowInterface> browser_;
  bool enabled_ = false;
  bool hidden_ = false;
  std::unique_ptr<views::EventMonitor> event_monitor_;
  base::CallbackListSubscription browser_did_close_subscription_;
};

}  // namespace bhahma::focus_mode

#endif  // BHAHMA_BROWSER_UI_VIEWS_FOCUS_MODE_FOCUS_MODE_CONTROLLER_H_
