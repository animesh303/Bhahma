// Copyright 2026 The Bhahma Authors.
//
// Bhahma's local new tab page (NAV-R7, NAV-T8).

#include <atomic>
#include <string>

#include "base/command_line.h"
#include "base/test/run_until.h"
#include "bhahma/components/url/bhahma_scheme.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_commands.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/common/webui_url_constants.h"
#include "chrome/test/base/in_process_browser_test.h"
#include "chrome/test/base/ui_test_utils.h"
#include "content/public/browser/web_contents.h"
#include "content/public/test/browser_test.h"
#include "content/public/test/browser_test_utils.h"
#include "content/public/test/url_loader_interceptor.h"
#include "net/test/embedded_test_server/embedded_test_server.h"
#include "testing/gtest/include/gtest/gtest.h"
#include "url/gurl.h"

namespace bhahma {
namespace {

class BhahmaNtpBrowserTest : public InProcessBrowserTest {
 protected:
  content::WebContents* active() {
    return browser()->GetTabStripModel()->GetActiveWebContents();
  }

  // Opens a new tab the way Ctrl+T does and waits for the page to render.
  void OpenNewTab() {
    ui_test_utils::NavigateToURLWithDisposition(
        browser(), GURL(chrome::kChromeUINewTabURL),
        WindowOpenDisposition::kNewForegroundTab,
        ui_test_utils::BROWSER_TEST_WAIT_FOR_LOAD_STOP);
    ASSERT_TRUE(base::test::RunUntil([&] {
      return content::EvalJs(active(), "document.body.dataset.loaded === 'true'")
                 .ExtractBool();
    }));
  }
};

IN_PROC_BROWSER_TEST_F(BhahmaNtpBrowserTest, NewTabIsLocalNtp) {
  OpenNewTab();
  EXPECT_EQ(active()->GetPrimaryMainFrame()->GetLastCommittedURL(),
            GURL(kNtpURL));
  // The location bar keeps showing the new tab page, not the internal URL.
  EXPECT_EQ(active()->GetVisibleURL(), GURL(chrome::kChromeUINewTabURL));
}

// AC1: the page makes no network requests.
IN_PROC_BROWSER_TEST_F(BhahmaNtpBrowserTest, NoNetworkRequests) {
  std::atomic<int> web_requests{0};
  content::URLLoaderInterceptor interceptor(base::BindRepeating(
      [](std::atomic<int>* count,
         content::URLLoaderInterceptor::RequestParams* params) {
        if (params->url_request.url.SchemeIsHTTPOrHTTPS()) {
          LOG(ERROR) << "NTP web request: " << params->url_request.url;
          ++*count;
        }
        return false;  // Let it through; only count.
      },
      &web_requests));
  OpenNewTab();
  EXPECT_EQ(web_requests, 0);
}

IN_PROC_BROWSER_TEST_F(BhahmaNtpBrowserTest, RestoresRecentlyClosed) {
  ASSERT_TRUE(embedded_test_server()->Start());
  const GURL page = embedded_test_server()->GetURL("/title2.html");
  ui_test_utils::NavigateToURLWithDisposition(
      browser(), page, WindowOpenDisposition::kNewForegroundTab,
      ui_test_utils::BROWSER_TEST_WAIT_FOR_LOAD_STOP);
  const int closed_index = browser()->GetTabStripModel()->active_index();
  browser()->GetTabStripModel()->CloseWebContentsAt(closed_index,
                                                    TabCloseTypes::CLOSE_CREATE_HISTORICAL_TAB);

  OpenNewTab();
  ASSERT_TRUE(base::test::RunUntil([&] {
    return content::EvalJs(active(),
                           "document.querySelectorAll('#closed button').length")
               .ExtractInt() > 0;
  }));
  const int before = browser()->GetTabStripModel()->count();
  ASSERT_TRUE(content::ExecJs(
      active(), "document.querySelector('#closed button').click()"));
  ASSERT_TRUE(base::test::RunUntil(
      [&] { return browser()->GetTabStripModel()->count() == before + 1; }));
}

// --bhahma-upstream-defaults keeps Chromium's new tab page.
class BhahmaNtpUpstreamBrowserTest : public InProcessBrowserTest {
 protected:
  void SetUpCommandLine(base::CommandLine* command_line) override {
    InProcessBrowserTest::SetUpCommandLine(command_line);
    command_line->AppendSwitch("bhahma-upstream-defaults");
  }
};

IN_PROC_BROWSER_TEST_F(BhahmaNtpUpstreamBrowserTest, UpstreamNtp) {
  ui_test_utils::NavigateToURLWithDisposition(
      browser(), GURL(chrome::kChromeUINewTabURL),
      WindowOpenDisposition::kNewForegroundTab,
      ui_test_utils::BROWSER_TEST_WAIT_FOR_LOAD_STOP);
  EXPECT_NE(browser()
                ->GetTabStripModel()
                ->GetActiveWebContents()
                ->GetPrimaryMainFrame()
                ->GetLastCommittedURL(),
            GURL(kNtpURL));
}

}  // namespace
}  // namespace bhahma
