// Copyright 2026 The Bhahma Authors.
//
// The prod / staging frame tint (GUARD-R2, GUARD-T2). The AWS config is a
// temp file (AWS_CONFIG_FILE); nothing touches ~/.aws.

#include <string>

#include "base/environment.h"
#include "base/files/file_util.h"
#include "base/files/scoped_temp_dir.h"
#include "base/test/run_until.h"
#include "base/threading/thread_restrictions.h"
#include "bhahma/browser/aws/aws_mode.h"
#include "bhahma/browser/aws/aws_profile_service.h"
#include "bhahma/browser/aws/aws_profile_service_factory.h"
#include "bhahma/browser/containers/container_identity.h"
#include "bhahma/browser/containers/container_service.h"
#include "bhahma/browser/ui/views/containers/frame_tint.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/themes/theme_service.h"
#include "chrome/browser/themes/theme_service_factory.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/browser/ui/views/frame/browser_frame_view.h"
#include "chrome/browser/ui/views/frame/browser_view.h"
#include "chrome/browser/ui/views/frame/browser_widget.h"
#include "chrome/test/base/in_process_browser_test.h"
#include "components/prefs/pref_service.h"
#include "content/public/browser/web_contents.h"
#include "content/public/test/browser_test.h"
#include "content/public/test/browser_test_utils.h"
#include "net/test/embedded_test_server/embedded_test_server.h"
#include "testing/gtest/include/gtest/gtest.h"
#include "ui/color/color_id.h"
#include "ui/color/color_provider.h"
#include "ui/gfx/color_utils.h"
#include "url/gurl.h"

namespace bhahma {
namespace {

using containers::Container;
using containers::ContainerService;
using containers::ContainerServiceFactory;

constexpr char kConfig[] =
    "[profile acme-prod]\n"
    "sso_account_id = 111122223333\n"
    "bhahma_env = prod\n"
    "[profile acme-staging]\n"
    "sso_account_id = 222233334444\n"
    "bhahma_env = staging\n"
    "[profile acme-dev]\n"
    "sso_account_id = 444455556666\n"
    "bhahma_env = dev\n";

class EnvFrameTintBrowserTest : public InProcessBrowserTest {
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
  void SetUpOnMainThread() override {
    InProcessBrowserTest::SetUpOnMainThread();
    ASSERT_TRUE(embedded_test_server()->Start());
    browser()->GetProfile()->GetPrefs()->SetBoolean(aws::kAwsModeEnabledPref,
                                                    true);
    aws::AwsProfileService* profiles =
        aws::AwsProfileServiceFactory::GetForProfile(browser()->GetProfile());
    ASSERT_TRUE(profiles);
    profiles->GetProfiles();
    ASSERT_TRUE(base::test::RunUntil([&] { return profiles->loaded(); }));
  }

  TabStripModel* tabs() { return browser()->GetTabStripModel(); }
  content::WebContents* Open(const std::string& aws_profile) {
    ContainerService* service =
        ContainerServiceFactory::GetForProfile(browser()->GetProfile());
    const Container container = service->EnsureForProfile(aws_profile);
    content::WebContents* contents =
        service->OpenTab(browser(), container.id,
                         embedded_test_server()->GetURL("/title1.html"));
    EXPECT_TRUE(contents);
    EXPECT_TRUE(content::WaitForLoadStop(contents));
    return contents;
  }
  const BrowserFrameView* frame_view() {
    return BrowserView::GetBrowserViewForBrowser(browser())
        ->browser_widget()
        ->GetFrameView();
  }
  SkColor Frame() {
    return frame_view()->GetFrameColor(BrowserFrameActiveState::kActive);
  }
  SkColor ThemeFrame() {
    return frame_view()->GetColorProvider()->GetColor(ui::kColorFrameActive);
  }

 private:
  base::ScopedTempDir config_dir_;
};

// AC1 and AC2: prod tints red, staging amber, at 3:1 or more against the
// theme's frame; dev and normal tabs do not tint; switching tabs follows.
IN_PROC_BROWSER_TEST_F(EnvFrameTintBrowserTest, FollowsActiveTab) {
  content::WebContents* normal = tabs()->GetActiveWebContents();
  EXPECT_EQ(Frame(), ThemeFrame());

  content::WebContents* prod = Open("acme-prod");
  ASSERT_EQ(tabs()->GetActiveWebContents(), prod);
  ASSERT_TRUE(containers::ContainerIdForContents(prod));
  std::optional<containers::ContainerIdentity> identity =
      containers::IdentityForContents(prod);
  ASSERT_TRUE(identity);
  ASSERT_EQ(identity->env, aws::AwsEnv::kProd);
  ASSERT_EQ(BrowserView::GetBrowserViewForBrowser(browser())
                ->GetActiveWebContents(),
            prod);
  const SkColor prod_frame = Frame();
  EXPECT_EQ(prod_frame,
            MixFrameTint(containers::kProdColor, ThemeFrame()));
  EXPECT_GE(color_utils::GetContrastRatio(prod_frame, ThemeFrame()),
            kMinFrameTintContrast);
  EXPECT_GT(SkColorGetR(prod_frame), SkColorGetG(prod_frame));

  content::WebContents* staging = Open("acme-staging");
  ASSERT_EQ(tabs()->GetActiveWebContents(), staging);
  EXPECT_EQ(Frame(), MixFrameTint(containers::kStagingColor, ThemeFrame()));
  EXPECT_NE(Frame(), prod_frame);

  Open("acme-dev");
  EXPECT_EQ(Frame(), ThemeFrame());

  tabs()->ActivateTabAt(tabs()->GetIndexOfWebContents(prod));
  EXPECT_EQ(Frame(), prod_frame);
  tabs()->ActivateTabAt(tabs()->GetIndexOfWebContents(normal));
  EXPECT_EQ(Frame(), ThemeFrame());
}

// AC1 with a theme: a red theme frame still gets a tint 3:1 away from it,
// and theme frame images give way to the tint.
IN_PROC_BROWSER_TEST_F(EnvFrameTintBrowserTest, ContrastWithThemes) {
  ThemeService* themes =
      ThemeServiceFactory::GetForProfile(browser()->GetProfile());
  for (SkColor theme : {SkColorSetRGB(0xC0, 0x20, 0x20), SK_ColorBLACK,
                        SK_ColorWHITE, SkColorSetRGB(0x80, 0x80, 0x80)}) {
    themes->BuildAutogeneratedThemeFromColor(theme);
    content::WebContents* prod = Open("acme-prod");
    ASSERT_EQ(tabs()->GetActiveWebContents(), prod);
    EXPECT_GE(color_utils::GetContrastRatio(Frame(), ThemeFrame()),
              kMinFrameTintContrast)
        << std::hex << theme;
    EXPECT_FALSE(
        frame_view()->GetCustomBackgroundId(BrowserFrameActiveState::kActive));
    tabs()->CloseWebContentsAt(tabs()->GetIndexOfWebContents(prod),
                               TabCloseTypes::CLOSE_NONE);
  }
  // Every frame colour, in steps: the mix always reaches 3:1.
  for (int v = 0; v <= 255; v += 15) {
    for (SkColor tint : {containers::kProdColor, containers::kStagingColor}) {
      const SkColor frame = SkColorSetRGB(v, 255 - v, v / 2);
      EXPECT_GE(color_utils::GetContrastRatio(MixFrameTint(tint, frame), frame),
                kMinFrameTintContrast)
          << v;
    }
  }
}

}  // namespace
}  // namespace bhahma
