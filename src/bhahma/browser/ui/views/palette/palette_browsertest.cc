// Copyright 2026 The Bhahma Authors.
//
// The Ctrl+K command palette (NAV-R5, NAV-T6). The tests open the real bubble
// through the command, then query the page's handler directly.

#include <string>
#include <vector>

#include "base/environment.h"
#include "base/files/file_util.h"
#include "base/files/scoped_temp_dir.h"
#include "base/strings/string_number_conversions.h"
#include "base/threading/thread_restrictions.h"
#include "base/strings/utf_string_conversions.h"
#include "base/run_loop.h"
#include "base/test/run_until.h"
#include "base/test/test_future.h"
#include "base/time/time.h"
#include "bhahma/browser/aws/aws_mode.h"
#include "bhahma/browser/aws/aws_profile_service.h"
#include "bhahma/browser/aws/aws_profile_service_factory.h"
#include "bhahma/browser/ui/views/palette/palette_controller.h"
#include "bhahma/browser/ui/webui/palette/palette.mojom.h"
#include "bhahma/browser/ui/webui/palette/palette_handler.h"
#include "bhahma/browser/ui/webui/palette/palette_ui.h"
#include "chrome/app/chrome_command_ids.h"
#include "chrome/browser/bookmarks/bookmark_model_factory.h"
#include "chrome/browser/extensions/chrome_test_extension_loader.h"
#include "chrome/browser/ui/extensions/extensions_container.h"
#include "chrome/browser/ui/toolbar/toolbar_action_view_model.h"
#include "chrome/browser/ui/toolbar/toolbar_actions_model.h"
#include "extensions/common/extension.h"
#include "extensions/test/test_extension_dir.h"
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
#include "components/prefs/pref_service.h"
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

namespace bhahma::palette {
namespace {

// PAL-T6: AWS results in the palette, only while AWS mode is on.
class PaletteAwsBrowserTest : public PaletteBrowserTest {
 protected:
  void SetAwsMode(bool on) {
    browser()->GetProfile()->GetPrefs()->SetBoolean(
        bhahma::aws::kAwsModeEnabledPref, on);
  }
  GURL ActiveUrl() {
    return browser()->GetTabStripModel()->GetActiveWebContents()
        ->GetVisibleURL();
  }
  static bool HasAws(const std::vector<mojom::ResultPtr>& results) {
    for (const auto& r : results) {
      if (r->kind == mojom::ResultKind::kAws) {
        return true;
      }
    }
    return false;
  }
};

IN_PROC_BROWSER_TEST_F(PaletteAwsBrowserTest, OffNoAwsResults) {
  OpenPalette();
  EXPECT_FALSE(HasAws(Query("lambda")));
  EXPECT_FALSE(HasAws(Query("arn:aws:s3:::my-bucket")));
}

IN_PROC_BROWSER_TEST_F(PaletteAwsBrowserTest, ServiceOpensConsole) {
  SetAwsMode(true);
  OpenPalette();
  std::vector<mojom::ResultPtr> results = Query("lambda");
  const mojom::Result* lambda = Find(results, mojom::ResultKind::kAws, "Lambda");
  ASSERT_TRUE(lambda);
  handler()->Activate(lambda->id);
  ASSERT_TRUE(base::test::RunUntil(
      [&] { return ActiveUrl().DomainIs("console.aws.amazon.com"); }));
  EXPECT_TRUE(ActiveUrl().path().starts_with("/lambda/")) << ActiveUrl();
}

IN_PROC_BROWSER_TEST_F(PaletteAwsBrowserTest, ArnIsTopResult) {
  SetAwsMode(true);
  OpenPalette();
  std::vector<mojom::ResultPtr> results =
      Query("arn:aws:dynamodb:eu-west-1:111122223333:table/orders");
  ASSERT_FALSE(results.empty());
  EXPECT_EQ(results.front()->kind, mojom::ResultKind::kAws);
  handler()->Activate(results.front()->id);
  ASSERT_TRUE(base::test::RunUntil([&] {
    return ActiveUrl().host() == "eu-west-1.console.aws.amazon.com";
  }));
  EXPECT_TRUE(ActiveUrl().path().starts_with("/dynamodbv2/")) << ActiveUrl();
}

IN_PROC_BROWSER_TEST_F(PaletteAwsBrowserTest, SwitchRegion) {
  SetAwsMode(true);
  ASSERT_TRUE(ui_test_utils::NavigateToURL(
      browser(), GURL("https://eu-west-1.console.aws.amazon.com/lambda/home?"
                      "region=eu-west-1#/functions")));
  OpenPalette();
  std::vector<mojom::ResultPtr> results = Query("switch region ap-south-1");
  const mojom::Result* region =
      Find(results, mojom::ResultKind::kAws, "Switch region to ap-south-1");
  ASSERT_TRUE(region);
  // Not offered for the region the page is already in.
  EXPECT_FALSE(Find(Query("switch region eu-west-1"), mojom::ResultKind::kAws,
                    "Switch region to eu-west-1"));
  handler()->Activate(region->id);
  ASSERT_TRUE(base::test::RunUntil([&] {
    return ActiveUrl().host() == "ap-south-1.console.aws.amazon.com";
  }));
  EXPECT_EQ(ActiveUrl().query(), "region=ap-south-1");
  EXPECT_EQ(ActiveUrl().ref(), "/functions");
}

// Ids come from the page: unknown services and regions do nothing.
IN_PROC_BROWSER_TEST_F(PaletteAwsBrowserTest, IgnoresForgedIds) {
  SetAwsMode(true);
  ASSERT_TRUE(ui_test_utils::NavigateToURL(
      browser(), GURL("https://eu-west-1.console.aws.amazon.com/ec2/home")));
  const GURL before = ActiveUrl();
  const int tabs = browser()->GetTabStripModel()->count();
  for (const char* id :
       {"aws-region:evil.example.com", "aws-svc:no-such-service",
        "aws-arn:javascript:alert(1)"}) {
    OpenPalette();
    handler()->Activate(id);
    // Activating closes the palette; wait, so the next open is an open.
    ASSERT_TRUE(base::test::RunUntil(
        [&] { return !controller()->GetBubbleWidget(); }));
  }
  base::RunLoop().RunUntilIdle();
  EXPECT_EQ(ActiveUrl(), before);
  EXPECT_EQ(browser()->GetTabStripModel()->count(), tabs);
}

}  // namespace
}  // namespace bhahma::palette

namespace bhahma::palette {
namespace {

// NAV-R5: installed extensions' actions are palette results. Activating one
// runs its action, or opens its popup, as the Extensions menu does.
class PaletteExtensionsBrowserTest : public PaletteBrowserTest {
 protected:
  // An unpacked MV3 extension written to a temp dir. Without a popup, a
  // click opens a tab (action.onClicked); with one, the popup shows.
  scoped_refptr<const ::extensions::Extension> Load(
      ::extensions::TestExtensionDir& dir,
      const std::string& name,
      bool popup) {
    dir.WriteManifest(
        "{\"manifest_version\": 3, \"name\": \"" + name +
        "\", \"version\": \"1\", \"background\": "
        "{\"service_worker\": \"sw.js\"}, \"action\": {" +
        (popup ? "\"default_popup\": \"popup.html\"" : "") + "}}");
    dir.WriteFile(FILE_PATH_LITERAL("sw.js"),
                  "chrome.action.onClicked.addListener(() => "
                  "chrome.tabs.create({url: 'about:blank'}));");
    dir.WriteFile(FILE_PATH_LITERAL("popup.html"),
                  "<!doctype html><title>popup</title><p>Popup</p>");
    ::extensions::ChromeTestExtensionLoader loader(browser()->GetProfile());
    return loader.LoadExtension(dir.UnpackedPath());
  }
  bool ActionsReady() {
    ToolbarActionsModel* model =
        ToolbarActionsModel::Get(browser()->GetProfile());
    return model && model->actions_initialized();
  }
};

IN_PROC_BROWSER_TEST_F(PaletteExtensionsBrowserTest, RunsAction) {
  ::extensions::TestExtensionDir dir;
  scoped_refptr<const ::extensions::Extension> extension =
      Load(dir, "Quokka Clipper", /*popup=*/false);
  ASSERT_TRUE(extension);
  ASSERT_TRUE(base::test::RunUntil([&] { return ActionsReady(); }));
  OpenPalette();
  std::vector<mojom::ResultPtr> results = Query("quokka");
  const mojom::Result* result =
      Find(results, mojom::ResultKind::kExtension, "Quokka Clipper");
  ASSERT_TRUE(result);
  EXPECT_EQ(result->id, "ext:" + extension->id());
  // Not offered for an empty query.
  EXPECT_FALSE(Find(Query(""), mojom::ResultKind::kExtension,
                    "Quokka Clipper"));

  const int tabs = browser()->GetTabStripModel()->count();
  handler()->Activate(result->id);
  EXPECT_TRUE(base::test::RunUntil(
      [&] { return browser()->GetTabStripModel()->count() == tabs + 1; }));
}

IN_PROC_BROWSER_TEST_F(PaletteExtensionsBrowserTest, OpensPopup) {
  ::extensions::TestExtensionDir dir;
  scoped_refptr<const ::extensions::Extension> extension =
      Load(dir, "Wombat Notes", /*popup=*/true);
  ASSERT_TRUE(extension);
  ASSERT_TRUE(base::test::RunUntil([&] { return ActionsReady(); }));
  OpenPalette();
  // Keep the results alive: Find() points into them.
  const std::vector<mojom::ResultPtr> results = Query("wombat");
  const mojom::Result* result =
      Find(results, mojom::ResultKind::kExtension, "Wombat Notes");
  ASSERT_TRUE(result);
  const std::string id = result->id;
  handler()->Activate(id);
  ExtensionsContainer* container = ExtensionsContainer::From(*browser());
  ASSERT_TRUE(container);
  EXPECT_TRUE(base::test::RunUntil([&] {
    ToolbarActionViewModel* action =
        container->GetActionForId(extension->id());
    return action && action->IsShowingPopup();
  }));
}

// An id for an extension that is not installed does nothing.
IN_PROC_BROWSER_TEST_F(PaletteExtensionsBrowserTest, IgnoresUnknownExtension) {
  OpenPalette();
  const int tabs = browser()->GetTabStripModel()->count();
  handler()->Activate("ext:aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa");
  base::RunLoop().RunUntilIdle();
  EXPECT_EQ(browser()->GetTabStripModel()->count(), tabs);
}

}  // namespace
}  // namespace bhahma::palette

namespace bhahma::palette {
namespace {

// CONT-R5: "Open console: <profile>" for each profile that can sign in. The
// config is a temp file (AWS_CONFIG_FILE); nothing touches ~/.aws. Signing in
// itself is ConsoleSignInBrowserTest's.
class PaletteConsoleBrowserTest : public PaletteAwsBrowserTest {
 protected:
  void SetUp() override {
    {
      base::ScopedAllowBlockingForTesting allow;
      ASSERT_TRUE(config_dir_.CreateUniqueTempDir());
      const base::FilePath config = config_dir_.GetPath().AppendASCII("config");
      ASSERT_TRUE(base::WriteFile(config,
                                  "[profile acme-prod]\n"
                                  "region = us-east-1\n"
                                  "sso_session = corp\n"
                                  "sso_account_id = 111122223333\n"
                                  "sso_role_name = Admin\n"
                                  "[profile keys]\n"
                                  "aws_access_key_id = AKIAEXAMPLE\n"
                                  "[sso-session corp]\n"
                                  "sso_start_url = https://corp.awsapps.com/start\n"
                                  "sso_region = us-east-1\n"));
      base::Environment::Create()->SetVar("AWS_CONFIG_FILE",
                                          config.AsUTF8Unsafe());
    }
    PaletteAwsBrowserTest::SetUp();
  }
  void TearDown() override {
    PaletteAwsBrowserTest::TearDown();
    base::Environment::Create()->UnSetVar("AWS_CONFIG_FILE");
  }
  base::ScopedTempDir config_dir_;
};

IN_PROC_BROWSER_TEST_F(PaletteConsoleBrowserTest, ListsSignInProfiles) {
  SetAwsMode(true);
  aws::AwsProfileService* profiles =
      aws::AwsProfileServiceFactory::GetForProfile(browser()->GetProfile());
  ASSERT_TRUE(profiles);
  profiles->GetProfiles();
  ASSERT_TRUE(base::test::RunUntil([&] { return profiles->loaded(); }));
  OpenPalette();
  std::vector<mojom::ResultPtr> results = Query("console acme");
  const mojom::Result* prod =
      Find(results, mojom::ResultKind::kAws, "Open console: acme-prod");
  ASSERT_TRUE(prod);
  EXPECT_EQ(prod->id, "aws-console:acme-prod");
  EXPECT_NE(prod->subtitle.find("111122223333"), std::string::npos);
  EXPECT_NE(prod->subtitle.find("Admin"), std::string::npos);
  // Static keys cannot federate, so they are not offered.
  EXPECT_FALSE(Find(Query("console keys"), mojom::ResultKind::kAws,
                    "Open console: keys"));
}

IN_PROC_BROWSER_TEST_F(PaletteConsoleBrowserTest, OffNoConsoleResults) {
  OpenPalette();
  EXPECT_FALSE(Find(Query("console acme"), mojom::ResultKind::kAws,
                    "Open console: acme-prod"));
}

}  // namespace
}  // namespace bhahma::palette
