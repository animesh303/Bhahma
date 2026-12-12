// Copyright 2026 The Bhahma Authors.
//
// PKG-T1 / PKG-R3 AC1: bhahma://about shows Bhahma's and Chromium's versions.

#include <string>

#include "bhahma/browser/update/update_prefs.h"
#include "bhahma/components/url/bhahma_scheme.h"
#include "bhahma/components/version/bhahma_version.h"
#include "chrome/browser/browser_process.h"
#include "chrome/browser/ui/browser.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/test/base/in_process_browser_test.h"
#include "chrome/test/base/ui_test_utils.h"
#include "components/prefs/pref_service.h"
#include "content/public/browser/web_contents.h"
#include "content/public/test/browser_test.h"
#include "content/public/test/browser_test_utils.h"
#include "url/gurl.h"

namespace bhahma {
namespace {

class AboutPageBrowserTest : public InProcessBrowserTest {
 protected:
  content::WebContents* web_contents() {
    return browser()->tab_strip_model()->GetActiveWebContents();
  }
  std::string Js(const std::string& script) {
    return content::EvalJs(web_contents(), script).ExtractString();
  }
};

IN_PROC_BROWSER_TEST_F(AboutPageBrowserTest, ShowsBothVersions) {
  ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(), GURL(kAboutURL)));
  EXPECT_EQ(Js("document.getElementById('version').textContent"),
            std::string(BhahmaVersion()));
  EXPECT_EQ(Js("document.getElementById('chromium').textContent"),
            std::string(ChromiumVersion()));
  EXPECT_EQ(Js("document.title"), "About Bhahma");
  // Dev builds have no manifest URL.
  EXPECT_EQ(Js("document.body.dataset.update"), "unconfigured");
}

IN_PROC_BROWSER_TEST_F(AboutPageBrowserTest, SaysWhenChecksAreOff) {
  g_browser_process->local_state()->SetBoolean(update::kCheckEnabledPref,
                                               false);
  ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(), GURL(kAboutURL)));
  EXPECT_EQ(Js("document.body.dataset.update"), "off");
  EXPECT_EQ(Js("getComputedStyle(document.getElementById('update-link-row'))"
               ".display"),
            "none");
}

}  // namespace
}  // namespace bhahma
