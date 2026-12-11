// Copyright 2026 The Bhahma Authors.

#include "bhahma/browser/ui/views/focus_mode/focus_mode_controller.h"

#include <algorithm>
#include <map>
#include <string_view>
#include <vector>

#include "base/no_destructor.h"
#include "chrome/app/chrome_command_ids.h"
#include "chrome/browser/ui/accelerator_table.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/views/frame/browser_frame_view.h"
#include "chrome/browser/ui/views/frame/browser_view.h"
#include "chrome/browser/ui/views/frame/browser_widget.h"
#include "chrome/browser/ui/views/frame/top_container_view.h"
#include "chrome/browser/ui/window_feature_controller/window_feature_controller.h"
#include "ui/display/screen.h"
#include "ui/events/event.h"
#include "ui/gfx/geometry/point.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/views/event_monitor.h"
#include "ui/views/view.h"
#include "ui/views/widget/widget.h"

namespace bhahma::focus_mode {
namespace {

// How close to the window's top or left edge the pointer must come to reveal.
constexpr int kRevealEdge = 4;
// How far past the revealed toolbar or rail the pointer must go to hide again.
constexpr int kHideMargin = 24;

using ControllerMap =
    std::map<BrowserWindowInterface*, std::unique_ptr<FocusModeController>>;

ControllerMap& Controllers() {
  static base::NoDestructor<ControllerMap> controllers;
  return *controllers;
}

// The vertical tab rail, found by class name: BrowserView only exposes it for
// tests.
views::View* FindRail(views::View* view) {
  if (std::string_view(view->GetClassName()) == "VerticalTabStripRegionView") {
    return view;
  }
  for (views::View* child : view->children()) {
    if (views::View* found = FindRail(child)) {
      return found;
    }
  }
  return nullptr;
}

// Whether `event` is the shortcut of a command that moves focus into the
// toolbar or rail. Those need the toolbar shown before they run: a hidden view
// cannot take focus.
bool IsRevealShortcut(const ui::KeyEvent& event) {
  static constexpr int kRevealCommands[] = {
      IDC_FOCUS_LOCATION, IDC_FOCUS_SEARCH,    IDC_FOCUS_TOOLBAR,
      IDC_FOCUS_NEXT_PANE, IDC_FOCUS_PREVIOUS_PANE, IDC_SHOW_APP_MENU,
  };
  static const base::NoDestructor<std::vector<AcceleratorMapping>>
      accelerators(GetAcceleratorList());
  const int modifiers =
      event.flags() & (ui::EF_SHIFT_DOWN | ui::EF_CONTROL_DOWN |
                       ui::EF_ALT_DOWN | ui::EF_COMMAND_DOWN);
  for (const AcceleratorMapping& mapping : *accelerators) {
    if (mapping.keycode == event.key_code() && mapping.modifiers == modifiers &&
        std::ranges::find(kRevealCommands, mapping.command_id) !=
            std::ranges::end(kRevealCommands)) {
      return true;
    }
  }
  return false;
}

}  // namespace

void ToggleFocusMode(BrowserWindowInterface* browser) {
  FocusModeController::GetOrCreate(browser)->Toggle();
}

// static
FocusModeController* FocusModeController::GetOrCreate(
    BrowserWindowInterface* browser) {
  ControllerMap& controllers = Controllers();
  auto it = controllers.find(browser);
  if (it == controllers.end()) {
    it = controllers
             .emplace(browser, std::unique_ptr<FocusModeController>(
                                   new FocusModeController(browser)))
             .first;
  }
  return it->second.get();
}

// static
FocusModeController* FocusModeController::Get(BrowserWindowInterface* browser) {
  auto it = Controllers().find(browser);
  return it == Controllers().end() ? nullptr : it->second.get();
}

FocusModeController::FocusModeController(BrowserWindowInterface* browser)
    : browser_(browser) {
  browser_did_close_subscription_ = browser->RegisterBrowserDidClose(
      base::BindRepeating([](BrowserWindowInterface* closed) {
        Controllers().erase(closed);
      }));
}

FocusModeController::~FocusModeController() {
  if (BrowserView* view = browser_view(); view && view->GetFocusManager()) {
    view->GetFocusManager()->RemoveFocusChangeListener(this);
  }
}

BrowserView* FocusModeController::browser_view() {
  return BrowserView::GetBrowserViewForBrowser(browser_);
}

void FocusModeController::Toggle() {
  BrowserView* view = browser_view();
  if (!view || !view->GetWidget()) {
    return;
  }
  enabled_ = !enabled_;
  if (enabled_) {
    event_monitor_ = views::EventMonitor::CreateWindowMonitor(
        this, view->GetWidget()->GetNativeWindow(),
        {ui::EventType::kMouseMoved, ui::EventType::kMouseExited,
         ui::EventType::kMouseDragged, ui::EventType::kKeyPressed});
    view->GetFocusManager()->AddFocusChangeListener(this);
    SetHidden(true);
  } else {
    event_monitor_.reset();
    view->GetFocusManager()->RemoveFocusChangeListener(this);
    SetHidden(false);
  }
}

void FocusModeController::SetHidden(bool hidden) {
  if (hidden_ == hidden) {
    return;
  }
  hidden_ = hidden;
  WindowFeatureController::From(browser_)->SetHiddenForFocusMode(hidden);
  if (BrowserView* view = browser_view()) {
    // The same relayout fullscreen does after hiding or showing the toolbar.
    view->ToolbarSizeChanged(/*is_animating=*/false);
    view->browser_widget()->GetFrameView()->OnFullscreenStateChanged();
    view->InvalidateLayout();
  }
}

bool FocusModeController::FocusInChrome() {
  BrowserView* view = browser_view();
  if (!view || !view->GetFocusManager()) {
    return false;
  }
  views::View* focused = view->GetFocusManager()->GetFocusedView();
  if (!focused) {
    return false;
  }
  if (view->top_container()->Contains(focused)) {
    return true;
  }
  views::View* rail = FindRail(view);
  return rail && rail->Contains(focused);
}

void FocusModeController::Update() {
  BrowserView* view = browser_view();
  if (!enabled_ || !view) {
    return;
  }
  const gfx::Point cursor =
      display::Screen::Get()->GetCursorScreenPoint();
  const gfx::Rect window = view->GetBoundsInScreen();
  if (hidden_) {
    const bool at_top = cursor.y() - window.y() <= kRevealEdge &&
                        window.Contains(cursor.x(), window.y());
    const bool at_left = cursor.x() - window.x() <= kRevealEdge &&
                         window.Contains(window.x(), cursor.y());
    if (at_top || at_left || FocusInChrome()) {
      SetHidden(false);
    }
    return;
  }
  if (FocusInChrome()) {
    return;
  }
  // Revealed: hide once the pointer is clear of the toolbar and the rail.
  gfx::Rect keep = view->top_container()->GetBoundsInScreen();
  if (views::View* rail = FindRail(view); rail && rail->GetVisible()) {
    keep.Union(rail->GetBoundsInScreen());
  }
  keep.Outset(kHideMargin);
  if (!keep.Contains(cursor)) {
    SetHidden(true);
  }
}

void FocusModeController::OnEvent(const ui::Event& event) {
  if (event.IsKeyEvent()) {
    // The monitor sees the key before the focus manager runs its command, so
    // the toolbar is laid out by the time the command focuses it.
    if (hidden_ && IsRevealShortcut(*event.AsKeyEvent())) {
      SetHidden(false);
      if (BrowserView* view = browser_view()) {
        view->GetWidget()->LayoutRootViewIfNecessary();
      }
    }
    return;
  }
  Update();
}

void FocusModeController::OnDidChangeFocus(views::View* focused_before,
                                           views::View* focused_now) {
  // Focus going nowhere (the window losing activation) is not a reason to
  // hide: only focus moving to the page, or the pointer leaving, is.
  if (!focused_now) {
    return;
  }
  Update();
}

}  // namespace bhahma::focus_mode
