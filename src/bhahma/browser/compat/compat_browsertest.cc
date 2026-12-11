// Copyright 2026 The Bhahma Authors.
//
// CompatNoSignin* browser tests (COMPAT-T2, COMPAT-R5).

#include "base/command_line.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/startup/infobar_utils.h"
#include "chrome/browser/ui/startup/startup_types.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/test/base/in_process_browser_test.h"
#include "components/infobars/content/content_infobar_manager.h"
#include "components/infobars/core/infobar.h"
#include "components/infobars/core/infobar_delegate.h"
#include "content/public/test/browser_test.h"
#include "google_apis/google_api_keys.h"
#include "testing/gtest/include/gtest/gtest.h"

namespace bhahma::compat {
namespace {

using CompatNoSigninBrowserTest = InProcessBrowserTest;

// Runs the real startup-infobar code with a command line that, unlike the test
// harness's own, does not suppress startup infobars. The build has no Google
// API keys, so upstream Chromium would add the API-keys infobar here.
IN_PROC_BROWSER_TEST_F(CompatNoSigninBrowserTest, NoMissingApiKeysInfoBar) {
  ASSERT_FALSE(google_apis::HasAPIKeyConfigured());

  base::CommandLine startup_command_line(base::CommandLine::NO_PROGRAM);
  AddInfoBarsIfNecessary(browser(), browser()->GetProfile(),
                         startup_command_line,
                         chrome::startup::IsFirstRun::kNo,
                         /*is_web_app=*/false,
                         /*is_post_crash_launch=*/false,
                         /*was_restarted=*/false);

  // Both the legacy path and the centralized BrowserInfoBarManager path end up
  // in the active tab's ContentInfoBarManager.
  content::WebContents* contents =
      browser()->GetTabStripModel()->GetActiveWebContents();
  auto* manager = infobars::ContentInfoBarManager::FromWebContents(contents);
  ASSERT_TRUE(manager);
  for (const auto& infobar : manager->infobars()) {
    EXPECT_NE(infobar->delegate()->GetIdentifier(),
              infobars::InfoBarDelegate::GOOGLE_API_KEYS_INFOBAR_DELEGATE);
  }
}

}  // namespace
}  // namespace bhahma::compat
