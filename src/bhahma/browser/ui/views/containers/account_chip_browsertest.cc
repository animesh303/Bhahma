// Copyright 2026 The Bhahma Authors.
//
// Container identity (CONT-R6, GUARD-R2 chip and band): the location bar's
// account chip and the tab colour band. The AWS config is a temp file
// (AWS_CONFIG_FILE); nothing touches ~/.aws.

#include <optional>
#include <string>

#include "base/environment.h"
#include "base/files/file_util.h"
#include "base/files/scoped_temp_dir.h"
#include "base/strings/utf_string_conversions.h"
#include "base/test/run_until.h"
#include "base/threading/thread_restrictions.h"
#include "bhahma/browser/aws/aws_mode.h"
#include "bhahma/browser/aws/aws_profile_service.h"
#include "bhahma/browser/aws/aws_profile_service_factory.h"
#include "bhahma/browser/containers/container_identity.h"
#include "bhahma/browser/containers/container_service.h"
#include "bhahma/browser/ui/views/containers/account_chip_view.h"
#include "bhahma/browser/ui/views/containers/tab_band.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/browser/ui/views/frame/browser_view.h"
#include "chrome/browser/ui/views/location_bar/location_bar_view.h"
#include "chrome/test/base/chrome_test_utils.h"
#include "chrome/test/base/in_process_browser_test.h"
#include "chrome/test/base/ui_test_utils.h"
#include "components/prefs/pref_service.h"
#include "components/tabs/public/tab_interface.h"
#include "content/public/browser/web_contents.h"
#include "content/public/test/browser_test.h"
#include "content/public/test/browser_test_utils.h"
#include "content/public/test/content_mock_cert_verifier.h"
#include "net/base/net_errors.h"
#include "net/dns/mock_host_resolver.h"
#include "net/test/embedded_test_server/embedded_test_server.h"
#include "testing/gtest/include/gtest/gtest.h"
#include "ui/views/accessibility/view_accessibility.h"
#include "ui/views/view_utils.h"
#include "url/gurl.h"

namespace bhahma {
namespace {

using containers::Container;
using containers::ContainerService;
using containers::ContainerServiceFactory;

constexpr char kConfig[] =
    "[profile acme-dev]\n"
    "region = us-east-1\n"
    "sso_session = corp\n"
    "sso_account_id = 444455556666\n"
    "sso_role_name = Dev\n"
    "bhahma_color = purple\n"
    "[profile acme-prod]\n"
    "region = us-east-1\n"
    "sso_session = corp\n"
    "sso_account_id = 111122223333\n"
    "sso_role_name = Admin\n"
    "bhahma_env = prod\n"
    "[sso-session corp]\n"
    "sso_start_url = https://corp.awsapps.com/start\n"
    "sso_region = us-east-1\n";

class AccountChipBrowserTest : public InProcessBrowserTest {
 protected:
  void SetUp() override {
    {
      base::ScopedAllowBlockingForTesting allow;
      ASSERT_TRUE(config_dir_.CreateUniqueTempDir());
      const base::FilePath config = config_dir_.GetPath().AppendASCII("config");
      ASSERT_TRUE(base::WriteFile(config, kConfig));
      base::Environment::Create()->SetVar("AWS_CONFIG_FILE",
                                          config.AsUTF8Unsafe());
    }
    InProcessBrowserTest::SetUp();
  }
  void TearDown() override {
    InProcessBrowserTest::TearDown();
    base::Environment::Create()->UnSetVar("AWS_CONFIG_FILE");
  }
  // Console URLs are https only.
  void SetUpCommandLine(base::CommandLine* command_line) override {
    InProcessBrowserTest::SetUpCommandLine(command_line);
    cert_verifier_.SetUpCommandLine(command_line);
  }
  void SetUpInProcessBrowserTestFixture() override {
    InProcessBrowserTest::SetUpInProcessBrowserTestFixture();
    cert_verifier_.SetUpInProcessBrowserTestFixture();
  }
  void TearDownInProcessBrowserTestFixture() override {
    cert_verifier_.TearDownInProcessBrowserTestFixture();
    InProcessBrowserTest::TearDownInProcessBrowserTestFixture();
  }
  void SetUpOnMainThread() override {
    InProcessBrowserTest::SetUpOnMainThread();
    cert_verifier_.mock_cert_verifier()->set_default_result(net::OK);
    host_resolver()->AddRule("*", "127.0.0.1");
    https_.ServeFilesFromSourceDirectory(GetChromeTestDataDir());
    ASSERT_TRUE(https_.Start());
    browser()->GetProfile()->GetPrefs()->SetBoolean(aws::kAwsModeEnabledPref,
                                                    true);
    aws::AwsProfileService* profiles =
        aws::AwsProfileServiceFactory::GetForProfile(browser()->GetProfile());
    ASSERT_TRUE(profiles);
    profiles->GetProfiles();
    ASSERT_TRUE(base::test::RunUntil([&] { return profiles->loaded(); }));
  }

  ContainerService* service() {
    return ContainerServiceFactory::GetForProfile(browser()->GetProfile());
  }
  TabStripModel* tabs() { return browser()->GetTabStripModel(); }
  GURL Console(const std::string& host, const std::string& path) {
    return https_.GetURL(host, path);
  }
  content::WebContents* Open(const std::string& aws_profile, const GURL& url) {
    const Container container = service()->EnsureForProfile(aws_profile);
    content::WebContents* contents =
        service()->OpenTab(browser(), container.id, url);
    EXPECT_TRUE(contents);
    EXPECT_TRUE(content::WaitForLoadStop(contents));
    return contents;
  }

  AccountChipView* chip() {
    LocationBarView* location_bar =
        BrowserView::GetBrowserViewForBrowser(browser())->GetLocationBarView();
    for (views::View* child : location_bar->children()) {
      if (AccountChipView* found = views::AsViewClass<AccountChipView>(child)) {
        return found;
      }
    }
    return nullptr;
  }
  bool ChipShows(const std::u16string& text) {
    AccountChipView* view = chip();
    return view && view->GetVisible() && view->GetText() == text;
  }
  static std::optional<SkColor> Band(content::WebContents* contents,
                                     bool active) {
    return ContainerBandColor(tabs::TabInterface::GetFromContents(contents),
                              active);
  }

 private:
  base::ScopedTempDir config_dir_;
  content::ContentMockCertVerifier cert_verifier_;
  net::EmbeddedTestServer https_{net::EmbeddedTestServer::TYPE_HTTPS};
};

// AC1: the chip shows profile · account · role · region, the region from the
// console URL, and follows navigation and the active tab.
IN_PROC_BROWSER_TEST_F(AccountChipBrowserTest, ShowsIdentityAndRegion) {
  ASSERT_TRUE(chip());
  EXPECT_FALSE(chip()->GetVisible());

  content::WebContents* dev =
      Open("acme-dev", Console("eu-west-1.console.aws.amazon.com",
                               "/title1.html"));
  ASSERT_EQ(tabs()->GetActiveWebContents(), dev);
  EXPECT_TRUE(base::test::RunUntil([&] {
    return ChipShows(u"acme-dev · 444455556666 · Dev · eu-west-1");
  })) << chip()->GetText();
  // A bounded chip: it is laid out in the location bar.
  EXPECT_GT(chip()->width(), 0);

  // The region= query wins over the host, and follows navigation.
  ASSERT_TRUE(content::NavigateToURL(
      dev, Console("console.aws.amazon.com", "/title1.html?region=ap-south-1")));
  EXPECT_TRUE(base::test::RunUntil([&] {
    return ChipShows(
        u"acme-dev · 444455556666 · Dev · ap-south-1");
  })) << chip()->GetText();

  // Off the console, the profile's own region.
  ASSERT_TRUE(content::NavigateToURL(dev, Console("example.com", "/title1.html")));
  EXPECT_TRUE(base::test::RunUntil([&] {
    return ChipShows(u"acme-dev · 444455556666 · Dev · us-east-1");
  })) << chip()->GetText();

  // A normal tab hides it; going back shows it again.
  ASSERT_TRUE(ui_test_utils::NavigateToURLWithDisposition(
      browser(), Console("example.com", "/title2.html"),
      WindowOpenDisposition::kNewForegroundTab,
      ui_test_utils::BROWSER_TEST_WAIT_FOR_LOAD_STOP));
  EXPECT_TRUE(base::test::RunUntil([&] { return !chip()->GetVisible(); }));
  tabs()->ActivateTabAt(tabs()->GetIndexOfWebContents(dev));
  EXPECT_TRUE(base::test::RunUntil([&] { return chip()->GetVisible(); }));
}

// AC2: screen readers get a full sentence, not the dotted chip text.
IN_PROC_BROWSER_TEST_F(AccountChipBrowserTest, AccessibleName) {
  Open("acme-dev", Console("eu-west-1.console.aws.amazon.com", "/title1.html"));
  ASSERT_TRUE(base::test::RunUntil([&] { return chip()->GetVisible(); }));
  EXPECT_EQ(chip()->GetViewAccessibility().GetCachedName(),
            u"AWS container acme-dev, account 444455556666, role Dev, region "
            u"eu-west-1");
  EXPECT_EQ(std::u16string(chip()->GetComputedTooltip()),
            chip()->GetViewAccessibility().GetCachedName());
}

// GUARD-R2: prod says PROD first; the active prod tab's band is red, an
// inactive one keeps its container colour.
IN_PROC_BROWSER_TEST_F(AccountChipBrowserTest, ProdChipAndBand) {
  content::WebContents* prod =
      Open("acme-prod", Console("us-west-2.console.aws.amazon.com",
                                "/title1.html"));
  EXPECT_TRUE(base::test::RunUntil([&] {
    return ChipShows(
        u"PROD · acme-prod · 111122223333 · Admin · "
        u"us-west-2");
  })) << chip()->GetText();
  EXPECT_NE(chip()->GetViewAccessibility().GetCachedName().find(
                u"production"),
            std::u16string::npos);

  EXPECT_EQ(Band(prod, /*active=*/true), containers::kProdColor);
  const SkColor inactive = *Band(prod, /*active=*/false);
  EXPECT_EQ(inactive, containers::BandColor("", "111122223333", "acme-prod"));
  EXPECT_NE(inactive, containers::kProdColor);
}

// CONT-R6: bhahma_color picks the band; without it, a stable hash of the
// account; normal tabs have none.
IN_PROC_BROWSER_TEST_F(AccountChipBrowserTest, BandColour) {
  content::WebContents* dev =
      Open("acme-dev", Console("example.com", "/title1.html"));
  EXPECT_EQ(Band(dev, true), containers::BandColorForName("purple"));
  EXPECT_EQ(Band(dev, false), containers::BandColorForName("Purple"));

  EXPECT_FALSE(Band(tabs()->GetWebContentsAt(0), true));
  EXPECT_FALSE(containers::BandColorForName("chartreuse"));
  // Stable: the same account always gets the same colour, any profile name.
  EXPECT_EQ(containers::BandColor("", "111122223333", "a"),
            containers::BandColor("", "111122223333", "b"));
  EXPECT_EQ(containers::BandColor("green", "111122223333", "a"),
            containers::BandColorForName("green"));
}

}  // namespace
}  // namespace bhahma
