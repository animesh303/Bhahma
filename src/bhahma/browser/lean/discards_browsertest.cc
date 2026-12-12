// Copyright 2026 The Bhahma Authors.
//
// LEAN-T10: chrome://discards reads the site engagement of every tab and of
// every top-chrome WebUI page. The WebUI toolbar lives in an off-the-record
// top-chrome profile without a SiteEngagementService, and the page crashed the
// browser (patch 0026). These tests keep it working.

#include "chrome/browser/browser_process.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/common/webui_url_constants.h"
#include "chrome/test/base/in_process_browser_test.h"
#include "chrome/test/base/ui_test_utils.h"
#include "components/prefs/pref_service.h"
#include "components/site_engagement/content/site_engagement_service.h"
#include "components/webui/chrome_urls/pref_names.h"
#include "content/public/browser/web_contents.h"
#include "content/public/test/browser_test.h"
#include "content/public/test/browser_test_utils.h"
#include "testing/gtest/include/gtest/gtest.h"
#include "url/gurl.h"

namespace bhahma::lean {
namespace {

using DiscardsBrowserTest = InProcessBrowserTest;

// Every tab's profile has a site engagement service (chrome://discards and
// the discard heuristics dereference it without a null check).
IN_PROC_BROWSER_TEST_F(DiscardsBrowserTest, TabsHaveSiteEngagement) {
  ASSERT_TRUE(ui_test_utils::NavigateToURLWithDisposition(
      browser(), GURL("about:blank"), WindowOpenDisposition::kNewForegroundTab,
      ui_test_utils::BROWSER_TEST_WAIT_FOR_LOAD_STOP));
  TabStripModel* tabs = browser()->tab_strip_model();
  for (int i = 0; i < tabs->count(); ++i) {
    content::WebContents* contents = tabs->GetWebContentsAt(i);
    Profile* profile =
        Profile::FromBrowserContext(contents->GetBrowserContext());
    EXPECT_TRUE(site_engagement::SiteEngagementService::Get(profile))
        << "tab " << i << " " << contents->GetVisibleURL()
        << " profile regular=" << profile->IsRegularProfile()
        << " otr=" << profile->IsOffTheRecord()
        << " same_as_browser=" << (profile == browser()->GetProfile());
  }
}

// chrome://discards lists the tabs without crashing the browser.
IN_PROC_BROWSER_TEST_F(DiscardsBrowserTest, DiscardsPageLoads) {
  g_browser_process->local_state()->SetBoolean(
      chrome_urls::kInternalOnlyUisEnabled, true);
  content::WebContents* contents =
      browser()->tab_strip_model()->GetActiveWebContents();
  ASSERT_TRUE(content::NavigateToURL(contents, GURL("chrome://discards")));
  constexpr char kCountRows[] = R"(
    new Promise(resolve => {
      const find = (root) => {
        for (const e of root.querySelectorAll('*')) {
          if (e.localName === 'discards-tab') return e;
          if (e.shadowRoot) { const f = find(e.shadowRoot); if (f) return f; }
        }
        return null;
      };
      const poll = () => {
        const el = find(document);
        if (el && el.tabInfos_ && el.tabInfos_.length) {
          resolve(el.tabInfos_.length);
        } else {
          setTimeout(poll, 50);
        }
      };
      poll();
    }))";
  EXPECT_GE(content::EvalJs(contents, kCountRows).ExtractInt(), 1);
}

}  // namespace
}  // namespace bhahma::lean
