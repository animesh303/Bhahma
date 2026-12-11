// Copyright 2026 The Bhahma Authors.
//
// LEAN-T7: the toolbar memory indicator is off by default, follows its pref,
// and shows the active tab's sampled memory.

#include "base/byte_size.h"
#include "base/test/run_until.h"
#include "bhahma/browser/lean/lean_prefs.h"
#include "bhahma/browser/ui/views/toolbar/tab_memory_button.h"
#include "bhahma/components/url/bhahma_scheme.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/performance_controls/tab_resource_usage_tab_helper.h"
#include "chrome/test/base/chrome_test_utils.h"
#include "chrome/test/base/platform_browser_test.h"
#include "components/prefs/pref_service.h"
#include "components/tabs/public/tab_interface.h"
#include "content/public/browser/web_contents.h"
#include "content/public/test/browser_test.h"
#include "testing/gtest/include/gtest/gtest.h"
#include "ui/base/interaction/element_tracker.h"
#include "ui/base/page_transition_types.h"
#include "ui/base/text/bytes_formatting.h"
#include "ui/events/event.h"
#include "ui/events/event_utils.h"
#include "ui/views/interaction/element_tracker_views.h"
#include "ui/views/test/button_test_api.h"
#include "ui/views/view_utils.h"
#include "url/gurl.h"

namespace bhahma {
namespace {

class TabMemoryButtonBrowserTest : public PlatformBrowserTest {
 protected:
  TabMemoryButton* button() {
    ui::TrackedElement* element =
        ui::ElementTracker::GetElementTracker()->GetElementInAnyContext(
            kTabMemoryButtonElementId);
    return element ? views::AsViewClass<TabMemoryButton>(
                         element->AsA<views::TrackedElementViews>()->view())
                   : nullptr;
  }

  // The button registers with the element tracker only while visible.
  bool Shown() { return button() && button()->GetVisible(); }

  PrefService* prefs() {
    return chrome_test_utils::GetProfile(this)->GetPrefs();
  }

  TabResourceUsageTabHelper* ActiveHelper() {
    return TabResourceUsageTabHelper::From(
        browser()->GetActiveTabInterface());
  }
};

IN_PROC_BROWSER_TEST_F(TabMemoryButtonBrowserTest, HiddenByDefault) {
  EXPECT_FALSE(prefs()->GetBoolean(lean::kShowTabMemoryPref));
  ActiveHelper()->SetMemoryUsage(base::MiB(123));
  EXPECT_FALSE(Shown());
}

IN_PROC_BROWSER_TEST_F(TabMemoryButtonBrowserTest, ShowsActiveTabMemory) {
  ActiveHelper()->SetMemoryUsage(base::MiB(123));
  prefs()->SetBoolean(lean::kShowTabMemoryPref, true);
  ASSERT_TRUE(base::test::RunUntil([&] { return Shown(); }));
  EXPECT_EQ(button()->GetText(), ui::FormatBytes(base::MiB(123)));

  // A new sample updates the label.
  ActiveHelper()->SetMemoryUsage(base::MiB(456));
  EXPECT_EQ(button()->GetText(), ui::FormatBytes(base::MiB(456)));

  // Switching it off hides it and stops listening.
  prefs()->SetBoolean(lean::kShowTabMemoryPref, false);
  EXPECT_FALSE(Shown());
  ActiveHelper()->SetMemoryUsage(base::MiB(789));
  EXPECT_FALSE(Shown());
}

IN_PROC_BROWSER_TEST_F(TabMemoryButtonBrowserTest, FollowsActiveTab) {
  prefs()->SetBoolean(lean::kShowTabMemoryPref, true);
  ActiveHelper()->SetMemoryUsage(base::MiB(100));
  ASSERT_TRUE(base::test::RunUntil([&] { return Shown(); }));

  ASSERT_TRUE(AddTabAtIndex(1, GURL("about:blank"), ui::PAGE_TRANSITION_TYPED));
  // The button asks for a sample of the new tab, which can overwrite a value
  // set here, so follow whatever the new tab's helper holds once it is
  // non-zero and differs from the first tab's.
  ASSERT_TRUE(base::test::RunUntil([&] {
    base::ByteSize usage = ActiveHelper()->GetMemoryUsage();
    return Shown() && !usage.is_zero() && usage != base::MiB(100) &&
           button()->GetText() == ui::FormatBytes(usage);
  }));
}

IN_PROC_BROWSER_TEST_F(TabMemoryButtonBrowserTest, ClickOpensPerformancePage) {
  prefs()->SetBoolean(lean::kShowTabMemoryPref, true);
  ActiveHelper()->SetMemoryUsage(base::MiB(100));
  ASSERT_TRUE(base::test::RunUntil([&] { return Shown(); }));

  views::test::ButtonTestApi(button()).NotifyClick(ui::MouseEvent(
      ui::EventType::kMousePressed, gfx::Point(), gfx::Point(),
      ui::EventTimeForNow(), ui::EF_LEFT_MOUSE_BUTTON, 0));
  ASSERT_TRUE(base::test::RunUntil([&] {
    return chrome_test_utils::GetActiveWebContents(this)->GetVisibleURL() ==
           GURL(kPerformanceURL);
  }));
}

}  // namespace
}  // namespace bhahma
