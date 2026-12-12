// Copyright 2026 The Bhahma Authors.
//
// NAV-T9: Ctrl+Tab cycles tabs in most-recently-used order. One press and
// release goes to the previous tab (NAV-R8 AC1); holding Ctrl and pressing
// Tab again goes further back, with an overlay.

#include "bhahma/browser/ui/views/mru_tabs/mru_tab_switcher.h"

#include <tuple>

#include "chrome/app/chrome_command_ids.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_commands.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/browser/ui/views/frame/browser_view.h"
#include "chrome/common/pref_names.h"
#include "chrome/test/base/in_process_browser_test.h"
#include "components/prefs/pref_service.h"
#include "content/public/test/browser_test.h"
#include "testing/gtest/include/gtest/gtest.h"
#include "ui/aura/client/focus_client.h"
#include "ui/aura/window.h"
#include "ui/aura/window_tree_host.h"
#include "ui/events/event.h"
#include "ui/events/event_sink.h"
#include "ui/events/keycodes/keyboard_codes.h"
#include "ui/views/widget/widget.h"

namespace bhahma::mru_tabs {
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

class MruTabsBrowserTest : public InProcessBrowserTest {
 protected:
  void SetUpOnMainThread() override {
    InProcessBrowserTest::SetUpOnMainThread();
    // Four tabs, used in the order 0, 1, 2, 3, then 1: MRU is 1, 3, 2, 0.
    for (int i = 0; i < 3; ++i) {
      chrome::ExecuteCommand(browser(), IDC_NEW_TAB);
    }
    for (int index : {0, 1, 2, 3, 1}) {
      Activate(index);
    }
    ASSERT_EQ(model()->active_index(), 1);
  }

  TabStripModel* model() { return browser()->GetTabStripModel(); }

  void Activate(int index) {
    model()->ActivateTabAt(index);
    // Distinct last-active times.
    base::PlatformThread::Sleep(base::Milliseconds(5));
  }

  void SendKey(ui::EventType type, ui::KeyboardCode key, int flags) {
    ui::KeyEvent event(type, key, flags);
    aura::Window* window = BrowserView::GetBrowserViewForBrowser(browser())
                               ->GetWidget()
                               ->GetNativeWindow();
    FocusForKeys(window);
    std::ignore = window->GetHost()->GetEventSink()->OnEventFromSource(&event);
  }

  void PressCtrl() {
    SendKey(ui::EventType::kKeyPressed, ui::VKEY_CONTROL, ui::EF_CONTROL_DOWN);
  }
  void PressTab(bool shift = false) {
    const int flags =
        ui::EF_CONTROL_DOWN | (shift ? ui::EF_SHIFT_DOWN : ui::EF_NONE);
    SendKey(ui::EventType::kKeyPressed, ui::VKEY_TAB, flags);
    SendKey(ui::EventType::kKeyReleased, ui::VKEY_TAB, flags);
  }
  void ReleaseCtrl() {
    SendKey(ui::EventType::kKeyReleased, ui::VKEY_CONTROL, ui::EF_NONE);
  }
};

IN_PROC_BROWSER_TEST_F(MruTabsBrowserTest, OnByDefault) {
  EXPECT_TRUE(browser()->GetProfile()->GetPrefs()->GetBoolean(
      prefs::kCtrlTabMru));
  EXPECT_TRUE(chrome::IsCtrlTabMruEnabled(browser()));
}

IN_PROC_BROWSER_TEST_F(MruTabsBrowserTest, MruOrder) {
  std::vector<tabs::TabInterface*> tabs = GetMruTabs(browser());
  ASSERT_EQ(tabs.size(), 4u);
  EXPECT_EQ(tabs[0], model()->GetTabAtIndex(1));
  EXPECT_EQ(tabs[1], model()->GetTabAtIndex(3));
  EXPECT_EQ(tabs[2], model()->GetTabAtIndex(2));
  EXPECT_EQ(tabs[3], model()->GetTabAtIndex(0));
}

// AC1: Ctrl+Tab and release returns to the previous tab.
IN_PROC_BROWSER_TEST_F(MruTabsBrowserTest, QuickSwitchGoesToPrevious) {
  PressCtrl();
  PressTab();
  ReleaseCtrl();
  EXPECT_EQ(model()->active_index(), 3);
  // And again: back to where it started.
  PressCtrl();
  PressTab();
  ReleaseCtrl();
  EXPECT_EQ(model()->active_index(), 1);
}

IN_PROC_BROWSER_TEST_F(MruTabsBrowserTest, HoldCtrlGoesFurtherBack) {
  PressCtrl();
  PressTab();
  PressTab();
  // Nothing switches while Ctrl is held.
  EXPECT_EQ(model()->active_index(), 1);
  MruTabSwitcher* switcher = MruTabSwitcher::Get(browser());
  ASSERT_TRUE(switcher);
  EXPECT_TRUE(switcher->cycling());
  EXPECT_EQ(switcher->selected_index(), 2u);
  switcher->ShowOverlayNowForTesting();
  ASSERT_TRUE(switcher->overlay_for_testing());
  EXPECT_TRUE(switcher->overlay_for_testing()->IsVisible());
  EXPECT_FALSE(switcher->overlay_for_testing()->IsActive());

  // Ctrl+Shift+Tab steps back one.
  PressTab(/*shift=*/true);
  EXPECT_EQ(switcher->selected_index(), 1u);
  PressTab();
  PressTab();
  ReleaseCtrl();
  EXPECT_EQ(model()->active_index(), 0);
  EXPECT_FALSE(switcher->cycling());
  EXPECT_FALSE(switcher->overlay_for_testing());
}

IN_PROC_BROWSER_TEST_F(MruTabsBrowserTest, EscapeCancels) {
  PressCtrl();
  PressTab();
  PressTab();
  SendKey(ui::EventType::kKeyPressed, ui::VKEY_ESCAPE, ui::EF_CONTROL_DOWN);
  ReleaseCtrl();
  EXPECT_EQ(model()->active_index(), 1);
}

// A tab closed during the cycle is skipped, not dereferenced.
IN_PROC_BROWSER_TEST_F(MruTabsBrowserTest, ClosedTabDuringCycle) {
  PressCtrl();
  PressTab();
  model()->CloseWebContentsAt(3, TabCloseTypes::CLOSE_NONE);
  ReleaseCtrl();
  EXPECT_EQ(model()->count(), 3);
  EXPECT_EQ(model()->active_index(), 1);
}

// With the setting off, Ctrl+Tab keeps Chromium's tab-strip order.
IN_PROC_BROWSER_TEST_F(MruTabsBrowserTest, SettingOffUsesStripOrder) {
  browser()->GetProfile()->GetPrefs()->SetBoolean(prefs::kCtrlTabMru, false);
  PressCtrl();
  PressTab();
  ReleaseCtrl();
  EXPECT_EQ(model()->active_index(), 2);
  EXPECT_FALSE(MruTabSwitcher::Get(browser()) &&
               MruTabSwitcher::Get(browser())->cycling());
}

}  // namespace
}  // namespace bhahma::mru_tabs
