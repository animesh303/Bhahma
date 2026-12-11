// Copyright 2026 The Bhahma Authors.

#include "bhahma/browser/ui/views/palette/palette_controller.h"

#include <map>

#include "base/no_destructor.h"
#include "bhahma/browser/ui/webui/palette/palette_ui.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/omnibox/omnibox_controller.h"
#include "chrome/browser/ui/omnibox/omnibox_edit_model.h"
#include "chrome/browser/ui/omnibox/omnibox_view.h"
#include "chrome/browser/ui/views/bubble/webui_bubble_manager.h"
#include "chrome/browser/ui/views/frame/browser_view.h"
#include "chrome/browser/ui/views/location_bar/location_bar_view.h"
#include "chrome/browser/ui/views/toolbar/toolbar_view.h"
#include "chrome/grit/generated_resources.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/views/bubble/bubble_border.h"
#include "ui/views/focus/focus_manager.h"
#include "ui/views/widget/widget.h"
#include "url/gurl.h"

namespace bhahma::palette {
namespace {

using ControllerMap =
    std::map<BrowserWindowInterface*, std::unique_ptr<PaletteController>>;

ControllerMap& Controllers() {
  static base::NoDestructor<ControllerMap> controllers;
  return *controllers;
}

// True while the user is typing in the location bar. Ctrl+K keeps Chromium's
// behaviour there (search for the typed text). A location bar that merely has
// focus, as on a new tab, does not count, or Ctrl+K would never open the
// palette from a new tab.
bool TypingInLocationBar(BrowserView* view) {
  LocationBarView* location_bar = view->GetLocationBarView();
  views::FocusManager* focus = view->GetFocusManager();
  if (!location_bar || !focus || !focus->GetFocusedView() ||
      !location_bar->Contains(focus->GetFocusedView())) {
    return false;
  }
  OmniboxController* omnibox = location_bar->GetOmniboxController();
  OmniboxView* view_text = location_bar->GetOmniboxView();
  return omnibox && view_text &&
         omnibox->edit_model()->user_input_in_progress() &&
         !view_text->GetText().empty();
}

}  // namespace

bool HandleCommandPaletteCommand(BrowserWindowInterface* browser) {
  BrowserView* view = BrowserView::GetBrowserViewForBrowser(browser);
  if (!view || TypingInLocationBar(view)) {
    return false;
  }
  PaletteController::GetOrCreate(browser)->Toggle();
  return true;
}

// static
PaletteController* PaletteController::GetOrCreate(
    BrowserWindowInterface* browser) {
  ControllerMap& controllers = Controllers();
  auto it = controllers.find(browser);
  if (it == controllers.end()) {
    it = controllers
             .emplace(browser,
                      std::unique_ptr<PaletteController>(
                          new PaletteController(browser)))
             .first;
  }
  return it->second.get();
}

PaletteController::PaletteController(BrowserWindowInterface* browser)
    : browser_(browser),
      bubble_manager_(WebUIBubbleManager::Create<PaletteUI>(
          browser,
          GURL(kPaletteURL),
          IDS_ACCNAME_TAB_SEARCH)) {
  browser_did_close_subscription_ = browser->RegisterBrowserDidClose(
      base::BindRepeating([](BrowserWindowInterface* closed) {
        Controllers().erase(closed);
      }));
}

PaletteController::~PaletteController() = default;

void PaletteController::Toggle() {
  if (GetBubbleWidget()) {
    Close();
  } else {
    Show();
  }
}

void PaletteController::Show() {
  BrowserView* view = BrowserView::GetBrowserViewForBrowser(browser_);
  if (!view || GetBubbleWidget()) {
    return;
  }
  // A point at the horizontal centre of the window, just below the toolbar;
  // the bubble hangs from it.
  gfx::Rect toolbar = view->toolbar()->GetBoundsInScreen();
  gfx::Rect window = view->GetBoundsInScreen();
  gfx::Rect anchor(window.CenterPoint().x(), toolbar.bottom(), 0, 0);
  bubble_manager_->ShowBubble(anchor, views::BubbleBorder::TOP_CENTER);
}

void PaletteController::Close() {
  bubble_manager_->CloseBubble();
}

views::Widget* PaletteController::GetBubbleWidget() const {
  return bubble_manager_->GetBubbleWidget();
}

}  // namespace bhahma::palette
