// Copyright 2026 The Bhahma Authors.
//
// Navigation UI defaults (specs/03-navigation-ui): the vertical rail (NAV-R1,
// NAV-T2), the single-row toolbar it gives (NAV-R3) and split view (NAV-R6,
// NAV-T7), all provided by upstream Chromium 160 and switched on by Bhahma.

#include "bhahma/browser/nav/nav_prefs.h"
#include "chrome/app/chrome_command_ids.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_commands.h"
#include "chrome/browser/ui/tabs/vertical_tab_strip_state_controller.h"
#include "chrome/browser/ui/views/frame/browser_view.h"
#include "chrome/browser/ui/views/frame/top_container_view.h"
#include "chrome/browser/ui/views/toolbar/toolbar_view.h"
#include "chrome/test/base/in_process_browser_test.h"
#include "components/prefs/pref_service.h"
#include "content/public/test/browser_test.h"
#include "testing/gtest/include/gtest/gtest.h"
#include "ui/views/view.h"

namespace bhahma::nav {
namespace {

using NavDefaultsBrowserTest = InProcessBrowserTest;

// NAV-R1: a fresh profile starts with the collapsed vertical rail.
IN_PROC_BROWSER_TEST_F(NavDefaultsBrowserTest, VerticalRailByDefault) {
  PrefService* prefs = browser()->GetProfile()->GetPrefs();
  EXPECT_TRUE(prefs->GetBoolean(kVerticalTabsEnabledPref));
  EXPECT_TRUE(prefs->GetBoolean(kVerticalTabsCollapsedPref));

  auto* state = tabs::VerticalTabStripStateController::From(browser());
  ASSERT_TRUE(state);
  EXPECT_TRUE(state->ShouldDisplayVerticalTabs());
  EXPECT_TRUE(state->IsCollapsed());
  EXPECT_TRUE(state->IsExpandOnHoverEnabled());
}

// NAV-R1 AC2: switching back to horizontal tabs needs no restart.
IN_PROC_BROWSER_TEST_F(NavDefaultsBrowserTest, SwitchToHorizontal) {
  auto* state = tabs::VerticalTabStripStateController::From(browser());
  ASSERT_TRUE(state);
  browser()->GetProfile()->GetPrefs()->SetBoolean(kVerticalTabsEnabledPref, false);
  EXPECT_FALSE(state->ShouldDisplayVerticalTabs());
  browser()->GetProfile()->GetPrefs()->SetBoolean(kVerticalTabsEnabledPref, true);
  EXPECT_TRUE(state->ShouldDisplayVerticalTabs());
}

// NAV-R3: with the rail, the top chrome is the toolbar row alone: no tab strip
// row (the bookmarks bar shows only on the NTP or when the user turns it on).
IN_PROC_BROWSER_TEST_F(NavDefaultsBrowserTest, SingleRowTopChrome) {
  BrowserView* view = BrowserView::GetBrowserViewForBrowser(browser());
  ASSERT_TRUE(view);
  view->DeprecatedLayoutImmediately();
  const views::View* toolbar = view->toolbar();
  ASSERT_TRUE(toolbar);
  EXPECT_EQ(view->top_container()->height(), toolbar->height());
  for (const views::View* child : view->top_container()->children()) {
    if (child != toolbar) {
      EXPECT_EQ(child->GetVisible() ? child->height() : 0, 0)
          << child->GetClassName();
    }
  }
  LOG(INFO) << "Bhahma top chrome height: " << toolbar->height() << " px";
}

// NAV-R6: split view is available in normal windows.
IN_PROC_BROWSER_TEST_F(NavDefaultsBrowserTest, SplitViewAvailable) {
  EXPECT_TRUE(chrome::IsCommandEnabled(browser(), IDC_NEW_SPLIT_TAB));
}

}  // namespace
}  // namespace bhahma::nav
