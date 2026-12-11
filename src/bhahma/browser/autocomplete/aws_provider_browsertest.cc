// Copyright 2026 The Bhahma Authors.
//
// PAL-T4 (OmniboxAwsArn*) and PAL-T5 (OmniboxAwsKeyword*): the omnibox opens
// the AWS console for a pasted ARN and for "aws <service>", only while AWS
// mode is on. Tests have no network: they check the URL navigated to.

#include <string>

#include "bhahma/browser/aws/aws_mode.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/test/base/in_process_browser_test.h"
#include "chrome/test/base/ui_test_utils.h"
#include "components/prefs/pref_service.h"
#include "content/public/browser/navigation_entry.h"
#include "content/public/browser/web_contents.h"
#include "content/public/test/browser_test.h"
#include "content/public/test/test_navigation_observer.h"
#include "testing/gtest/include/gtest/gtest.h"
#include "url/gurl.h"

namespace bhahma::aws {
namespace {

class OmniboxAwsBrowserTest : public InProcessBrowserTest {
 protected:
  void SetAwsMode(bool on) {
    browser()->GetProfile()->GetPrefs()->SetBoolean(kAwsModeEnabledPref, on);
  }

  // Types `text` into the omnibox, presses Enter, and returns the URL the
  // tab navigated to.
  GURL Submit(const std::string& text) {
    content::WebContents* contents =
        browser()->GetTabStripModel()->GetActiveWebContents();
    content::TestNavigationObserver observer(contents, 1);
    ui_test_utils::SendToOmniboxAndSubmit(browser(), text);
    observer.Wait();
    return observer.last_navigation_url();
  }
};

using OmniboxAwsArnBrowserTest = OmniboxAwsBrowserTest;
using OmniboxAwsKeywordBrowserTest = OmniboxAwsBrowserTest;

constexpr char kLambdaArn[] =
    "arn:aws:lambda:eu-west-1:111122223333:function:my-fn";

// PAL-R4 AC1: pasting an ARN and pressing Enter lands on the resource.
IN_PROC_BROWSER_TEST_F(OmniboxAwsArnBrowserTest, PasteArnOpensConsole) {
  SetAwsMode(true);
  const GURL url = Submit(kLambdaArn);
  EXPECT_EQ(url.host(), "eu-west-1.console.aws.amazon.com");
  EXPECT_EQ(url.path(), "/lambda/home");
  EXPECT_EQ(url.ref(), "/functions/my-fn");
}

IN_PROC_BROWSER_TEST_F(OmniboxAwsArnBrowserTest, S3BucketArn) {
  SetAwsMode(true);
  const GURL url = Submit("  arn:aws:s3:::my-bucket  ");
  EXPECT_EQ(url.host(), "s3.console.aws.amazon.com");
  EXPECT_EQ(url.path(), "/s3/buckets/my-bucket");
}

// CONT-R1: with AWS mode off, an ARN is just text (a search).
IN_PROC_BROWSER_TEST_F(OmniboxAwsArnBrowserTest, OffDoesNothing) {
  const GURL url = Submit(kLambdaArn);
  EXPECT_FALSE(url.DomainIs("console.aws.amazon.com")) << url;
}

// PAL-R5 AC1: "aws lam" opens the Lambda console.
IN_PROC_BROWSER_TEST_F(OmniboxAwsKeywordBrowserTest, AwsLamOpensLambda) {
  SetAwsMode(true);
  const GURL url = Submit("aws lam");
  EXPECT_TRUE(url.DomainIs("console.aws.amazon.com")) << url;
  EXPECT_TRUE(url.path().starts_with("/lambda/")) << url;
}

// The region follows the console page the user is on.
IN_PROC_BROWSER_TEST_F(OmniboxAwsKeywordBrowserTest, UsesCurrentRegion) {
  SetAwsMode(true);
  ASSERT_TRUE(ui_test_utils::NavigateToURL(
      browser(),
      GURL("https://ap-south-1.console.aws.amazon.com/ec2/home?region=ap-south-1")));
  const GURL url = Submit("aws lambda");
  EXPECT_EQ(url.host(), "ap-south-1.console.aws.amazon.com") << url;
}

IN_PROC_BROWSER_TEST_F(OmniboxAwsKeywordBrowserTest, OffDoesNothing) {
  const GURL url = Submit("aws lam");
  EXPECT_FALSE(url.DomainIs("console.aws.amazon.com")) << url;
}

}  // namespace
}  // namespace bhahma::aws
