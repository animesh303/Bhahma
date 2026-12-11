// Copyright 2026 The Bhahma Authors.
//
// The Ctrl+K command palette (NAV-R5, NAV-T6). The tests open the real bubble
// through the command, then query the page's handler directly.

#include <string>
#include <vector>

#include "base/strings/string_number_conversions.h"
#include "base/strings/utf_string_conversions.h"
#include "base/run_loop.h"
#include "base/test/run_until.h"
#include "base/test/test_future.h"
#include "base/time/time.h"
#include "bhahma/browser/ui/views/palette/palette_controller.h"
#include "bhahma/browser/ui/webui/palette/palette.mojom.h"
#include "bhahma/browser/ui/webui/palette/palette_handler.h"
#include "bhahma/browser/ui/webui/palette/palette_ui.h"
#include "chrome/app/chrome_command_ids.h"
#include "chrome/browser/bookmarks/bookmark_model_factory.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_commands.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/omnibox/omnibox_view.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/browser/ui/views/frame/browser_view.h"
#include "chrome/browser/ui/views/location_bar/location_bar_view.h"
#include "chrome/browser/ui/views/bubble/webui_bubble_dialog_view.h"
#include "chrome/browser/ui/views/bubble/webui_bubble_manager.h"
#include "chrome/browser/ui/webui/top_chrome/webui_contents_wrapper.h"
#include "chrome/test/base/in_process_browser_test.h"
#include "chrome/test/base/ui_test_utils.h"
#include "components/bookmarks/browser/bookmark_model.h"
#include "components/bookmarks/test/bookmark_test_helpers.h"
#include "content/public/browser/web_contents.h"
#include "content/public/browser/web_ui.h"
#include "content/public/test/browser_test.h"
#include "testing/gtest/include/gtest/gtest.h"
#include "ui/views/focus/focus_manager.h"
#include "ui/views/widget/widget.h"
#include "url/gurl.h"

namespace bhahma::palette {
namespace {

GURL TitledPage(const std::string& title) {
  return GURL("data:text/html,<title>" + title + "</title>");
}

class PaletteBrowserTest : public InProcessBrowserTest {
 protected:
  PaletteController* controller() {
    return PaletteController::GetOrCreate(browser());
  }

  // Opens the palette through its command and waits until the page has
  // rendered its first results and asked to be shown.
  void OpenPalette() {
    ASSERT_TRUE(chrome::ExecuteCommand(browser(), IDC_BHAHMA_COMMAND_PALETTE));
    // Parallel test runs move activation between windows; a bubble that
    // closes on deactivation would vanish before the test sees it.
    if (auto bubble = controller()
                          ->bubble_manager_for_testing()
                          ->bubble_view_for_testing()) {
      bubble->set_close_on_deactivate(false);
    }
    ASSERT_TRUE(base::test::RunUntil([&] {
      views::Widget* widget = controller()->GetBubbleWidget();
      return widget && widget->IsVisible();
    }));
  }

  PaletteHandler* handler() {
    WebUIContentsWrapper* wrapper =
        controller()->bubble_manager_for_testing()->GetContentsWrapper();
    if (!wrapper || !wrapper->web_contents()->GetWebUI()) {
      return nullptr;
    }
    auto* ui = wrapper->web_contents()
                   ->GetWebUI()
                   ->GetController()
                   ->GetAs<PaletteUI>();
    return ui ? ui->handler_for_testing() : nullptr;
  }

  std::vector<mojom::ResultPtr> Query(const std::string& query) {
    EXPECT_TRUE(handler());
    if (!handler()) {
      return {};
    }
    base::test::TestFuture<std::vector<mojom::ResultPtr>> future;
    handler()->Query(query, future.GetCallback());
    return future.Take();
  }

  static const mojom::Result* Find(const std::vector<mojom::ResultPtr>& results,
                                   mojom::ResultKind kind,
                                   const std::string& title) {
    for (const auto& r : results) {
      if (r->kind == kind && r->title == title) {
        return r.get();
      }
    }
    return nullptr;
  }
};

// AC1 path: Ctrl+K's command opens the bubble, the page loads, binds Mojo and
// shows itself; the command again closes it.
IN_PROC_BROWSER_TEST_F(PaletteBrowserTest, OpensAndCloses) {
  base::TimeTicks start = base::TimeTicks::Now();
  OpenPalette();
  LOG(INFO) << "Bhahma palette first open: "
            << (base::TimeTicks::Now() - start).InMilliseconds() << " ms";
  ASSERT_TRUE(handler());

  ASSERT_TRUE(chrome::ExecuteCommand(browser(), IDC_BHAHMA_COMMAND_PALETTE));
  ASSERT_TRUE(
      base::test::RunUntil([&] { return !controller()->GetBubbleWidget(); }));

  // The second open reuses the kept page.
  start = base::TimeTicks::Now();
  OpenPalette();
  LOG(INFO) << "Bhahma palette second open: "
            << (base::TimeTicks::Now() - start).InMilliseconds() << " ms";
}

// Open tabs match by title, and activating one switches to it.
IN_PROC_BROWSER_TEST_F(PaletteBrowserTest, FindsAndSwitchesToTab) {
  ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(), TitledPage("Alpha")));
  ASSERT_TRUE(AddTabAtIndex(1, TitledPage("Bravo"), ui::PAGE_TRANSITION_TYPED));
  ASSERT_EQ(browser()->GetTabStripModel()->active_index(), 1);

  OpenPalette();
  std::vector<mojom::ResultPtr> results = Query("alp");
  const mojom::Result* alpha = Find(results, mojom::ResultKind::kTab, "Alpha");
  ASSERT_TRUE(alpha);
  EXPECT_EQ(results.front()->title, "Alpha");
  EXPECT_EQ(alpha->title_matches, (std::vector<uint32_t>{0, 1, 2}));

  handler()->Activate(alpha->id);
  EXPECT_EQ(browser()->GetTabStripModel()->active_index(), 0);
  EXPECT_TRUE(
      base::test::RunUntil([&] { return !controller()->GetBubbleWidget(); }));
}

// An empty query lists the other open tabs and the common commands.
IN_PROC_BROWSER_TEST_F(PaletteBrowserTest, EmptyQuery) {
  ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(), TitledPage("Alpha")));
  ASSERT_TRUE(AddTabAtIndex(1, TitledPage("Bravo"), ui::PAGE_TRANSITION_TYPED));
  OpenPalette();
  std::vector<mojom::ResultPtr> results = Query("");
  EXPECT_TRUE(Find(results, mojom::ResultKind::kTab, "Alpha"));
  // The current tab is left out.
  EXPECT_FALSE(Find(results, mojom::ResultKind::kTab, "Bravo"));
  EXPECT_TRUE(Find(results, mojom::ResultKind::kCommand, "New tab"));
}

// Commands match by label and keywords, and run.
IN_PROC_BROWSER_TEST_F(PaletteBrowserTest, RunsCommand) {
  OpenPalette();
  std::vector<mojom::ResultPtr> results = Query("dup tab");
  const mojom::Result* duplicate =
      Find(results, mojom::ResultKind::kCommand, "Duplicate tab");
  ASSERT_TRUE(duplicate);
  EXPECT_TRUE(Find(Query("devtools"), mojom::ResultKind::kCommand,
                   "Developer tools"));

  int before = browser()->GetTabStripModel()->count();
  handler()->Activate(duplicate->id);
  EXPECT_TRUE(base::test::RunUntil([&] {
    return browser()->GetTabStripModel()->count() == before + 1;
  }));
}

// Ids that do not come from the catalog are ignored.
IN_PROC_BROWSER_TEST_F(PaletteBrowserTest, IgnoresUnknownIds) {
  OpenPalette();
  int before = browser()->GetTabStripModel()->count();
  handler()->Activate("cmd:" + base::NumberToString(IDC_EXIT));
  handler()->Activate("url:javascript:alert(1)");
  handler()->Activate("set:../../evil");
  handler()->Activate("tab:999999");
  EXPECT_EQ(browser()->GetTabStripModel()->count(), before);
}

IN_PROC_BROWSER_TEST_F(PaletteBrowserTest, FindsBookmarkAndSetting) {
  bookmarks::BookmarkModel* model =
      BookmarkModelFactory::GetForBrowserContext(browser()->GetProfile());
  bookmarks::test::WaitForBookmarkModelToLoad(model);
  model->AddURL(model->bookmark_bar_node(), 0, u"Quarterly report",
                GURL("https://example.com/report"));

  OpenPalette();
  std::vector<mojom::ResultPtr> results = Query("qrep");
  EXPECT_TRUE(
      Find(results, mojom::ResultKind::kBookmark, "Quarterly report"));
  EXPECT_TRUE(Find(Query("cookies"), mojom::ResultKind::kSetting,
                   "Settings: Cookies and site data"));
}

// Ctrl+K while typing in the location bar keeps Chromium's behaviour; with the
// location bar merely focused (as on a new tab) it opens the palette.
IN_PROC_BROWSER_TEST_F(PaletteBrowserTest, LocationBar) {
  chrome::FocusLocationBar(browser());
  LocationBarView* location_bar =
      BrowserView::GetBrowserViewForBrowser(browser())->GetLocationBarView();
  views::FocusManager* focus = location_bar->GetFocusManager();
  if (!focus->GetFocusedView() ||
      !location_bar->Contains(focus->GetFocusedView())) {
    // Keyboard focus needs an active window, which parallel test runs do not
    // guarantee.
    GTEST_SKIP() << "The window did not get keyboard focus";
  }
  OmniboxView* omnibox = location_bar->GetOmniboxView();
  omnibox->SetUserText(u"typed");
  ASSERT_TRUE(chrome::ExecuteCommand(browser(), IDC_BHAHMA_COMMAND_PALETTE));
  base::RunLoop().RunUntilIdle();
  EXPECT_FALSE(controller()->GetBubbleWidget());

  omnibox->SetUserText(u"");
  chrome::FocusLocationBar(browser());
  OpenPalette();
}

}  // namespace
}  // namespace bhahma::palette
