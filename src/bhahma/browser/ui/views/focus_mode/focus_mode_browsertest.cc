// Copyright 2026 The Bhahma Authors.
//
// NAV-T4: Focus mode hides the toolbar and the tab rail, keeps their commands,
// and shows them again on the pointer touching the top edge or on Ctrl+L.

#include "bhahma/browser/ui/views/focus_mode/focus_mode_controller.h"

#include <tuple>

#include "chrome/app/chrome_command_ids.h"
#include "chrome/browser/ui/browser_commands.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/views/frame/browser_view.h"
#include "chrome/browser/ui/views/frame/top_container_view.h"
#include "chrome/browser/ui/views/frame/vertical_tab_strip_region_view.h"
#include "chrome/browser/ui/window_feature_controller/window_feature_controller.h"
#include "chrome/test/base/in_process_browser_test.h"
#include "content/public/test/browser_test.h"
#include "testing/gtest/include/gtest/gtest.h"
#include "ui/aura/client/focus_client.h"
#include "ui/aura/window.h"
#include "ui/aura/window_tree_host.h"
#include "ui/events/event_sink.h"
#include "ui/events/keycodes/keyboard_codes.h"
#include "ui/events/event.h"
#include "ui/views/view.h"

namespace bhahma::focus_mode {
namespace {

// Synthetic key events go to the focused aura window. Under parallel test
// runs another test's window can take the OS focus, and the key would be
// dropped, so make the browser window the target first.
void FocusForKeys(aura::Window* window) {
  aura::client::FocusClient* focus = aura::client::GetFocusClient(window);
  if (focus && !window->Contains(focus->GetFocusedWindow())) {
    focus->FocusWindow(window);
  }
}

using WindowFeature = WindowFeatureController::WindowFeature;

class FocusModeBrowserTest : public InProcessBrowserTest {
 protected:
  BrowserView* browser_view() {
    return BrowserView::GetBrowserViewForBrowser(browser());
  }
  WindowFeatureController* features() {
    return WindowFeatureController::From(browser());
  }
  bool ToolbarShown() {
    return features()->SupportsWindowFeature(WindowFeature::kFeatureToolbar) &&
           features()->SupportsWindowFeature(WindowFeature::kFeatureTabStrip);
  }
  void Toggle() {
    ASSERT_TRUE(chrome::ExecuteCommand(browser(), IDC_BHAHMA_FOCUS_MODE));
    browser_view()->GetWidget()->LayoutRootViewIfNecessary();
  }
};

IN_PROC_BROWSER_TEST_F(FocusModeBrowserTest, HidesAndRestores) {
  const int toolbar_height = browser_view()->top_container()->height();
  ASSERT_GT(toolbar_height, 0);
  ASSERT_TRUE(ToolbarShown());

  Toggle();
  FocusModeController* controller = FocusModeController::Get(browser());
  ASSERT_TRUE(controller);
  EXPECT_TRUE(controller->enabled());
  EXPECT_TRUE(controller->hidden());
  EXPECT_FALSE(ToolbarShown());
  EXPECT_FALSE(browser_view()->IsToolbarVisible());
  // The vertical tab rail (on by default, NAV-R1) is hidden as well.
  views::View* rail =
      browser_view()->vertical_tab_strip_region_view_for_testing();
  ASSERT_TRUE(rail);
  EXPECT_TRUE(!rail->GetVisible() || rail->width() == 0)
      << "rail width " << rail->width();
  // The page gets the space.
  EXPECT_LT(browser_view()->top_container()->GetVisible()
                ? browser_view()->top_container()->height()
                : 0,
            toolbar_height);

  Toggle();
  EXPECT_FALSE(controller->enabled());
  EXPECT_TRUE(ToolbarShown());
  EXPECT_TRUE(browser_view()->IsToolbarVisible());
  EXPECT_EQ(browser_view()->top_container()->height(), toolbar_height);
  EXPECT_TRUE(rail->GetVisible());
  EXPECT_GT(rail->width(), 0);
}

// The hidden toolbar's commands stay enabled, so Ctrl+L, Ctrl+K and Ctrl+T
// still work in Focus mode.
IN_PROC_BROWSER_TEST_F(FocusModeBrowserTest, CommandsStayEnabled) {
  Toggle();
  ASSERT_FALSE(ToolbarShown());
  EXPECT_TRUE(chrome::IsCommandEnabled(browser(), IDC_FOCUS_LOCATION));
  EXPECT_TRUE(chrome::IsCommandEnabled(browser(), IDC_BHAHMA_COMMAND_PALETTE));
  EXPECT_TRUE(chrome::IsCommandEnabled(browser(), IDC_NEW_TAB));
  EXPECT_TRUE(chrome::IsCommandEnabled(browser(), IDC_BHAHMA_FOCUS_MODE));
}

// Ctrl+L reveals the toolbar before focusing the location bar, which keeps it
// shown while focus is there.
IN_PROC_BROWSER_TEST_F(FocusModeBrowserTest, CtrlLReveals) {
  Toggle();
  FocusModeController* controller = FocusModeController::Get(browser());
  ASSERT_TRUE(controller->hidden());

  // Through the window's event dispatcher, as a real key press arrives.
  ui::KeyEvent press(ui::EventType::kKeyPressed, ui::VKEY_L,
                     ui::EF_CONTROL_DOWN);
  aura::Window* window = browser_view()->GetWidget()->GetNativeWindow();
  FocusForKeys(window);
  std::ignore = window->GetHost()->GetEventSink()->OnEventFromSource(&press);

  EXPECT_FALSE(controller->hidden());
  EXPECT_TRUE(ToolbarShown());
  EXPECT_TRUE(browser_view()->IsToolbarVisible());
}

// Shortcuts that do not need the toolbar leave it hidden.
IN_PROC_BROWSER_TEST_F(FocusModeBrowserTest, OtherKeysKeepHidden) {
  Toggle();
  FocusModeController* controller = FocusModeController::Get(browser());
  ui::KeyEvent press(ui::EventType::kKeyPressed, ui::VKEY_A, ui::EF_NONE);
  aura::Window* window = browser_view()->GetWidget()->GetNativeWindow();
  FocusForKeys(window);
  std::ignore = window->GetHost()->GetEventSink()->OnEventFromSource(&press);
  EXPECT_TRUE(controller->hidden());
}

// Off in a new window, and per window: Focus mode in one window leaves the
// other alone.
IN_PROC_BROWSER_TEST_F(FocusModeBrowserTest, PerWindow) {
  Toggle();
  ASSERT_FALSE(ToolbarShown());
  BrowserWindowInterface* second = CreateBrowser(browser()->GetProfile());
  EXPECT_TRUE(WindowFeatureController::From(second)->SupportsWindowFeature(
      WindowFeature::kFeatureToolbar));
  EXPECT_FALSE(FocusModeController::Get(second));
}

}  // namespace
}  // namespace bhahma::focus_mode
