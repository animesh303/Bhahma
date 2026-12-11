// Copyright 2026 The Bhahma Authors.
//
// CONT-T6: container tabs (CONT-R3 AC1-AC3) through the production API, plus
// a Memory Saver discard and the console guard context (GUARD-R1/R3 seam).
// The AWS config is a temp file (AWS_CONFIG_FILE); nothing touches ~/.aws.

#include <memory>
#include <optional>
#include <string>

#include "base/environment.h"
#include "base/files/file_util.h"
#include "base/files/scoped_temp_dir.h"
#include "base/test/run_until.h"
#include "base/threading/thread_restrictions.h"
#include "bhahma/browser/aws/aws_mode.h"
#include "bhahma/browser/containers/container_service.h"
#include "bhahma/browser/containers/container_tab_helper.h"
#include "bhahma/browser/guardrails/console_guard.h"
#include "chrome/app/chrome_command_ids.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_commands.h"
#include "chrome/browser/resource_coordinator/tab_lifecycle_unit_external.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/test/base/in_process_browser_test.h"
#include "chrome/test/base/ui_test_utils.h"
#include "components/prefs/pref_service.h"
#include "content/public/browser/navigation_controller.h"
#include "content/public/browser/page_navigator.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/web_contents.h"
#include "content/public/test/browser_test.h"
#include "content/public/test/browser_test_utils.h"
#include "content/public/test/test_navigation_observer.h"
#include "net/dns/mock_host_resolver.h"
#include "net/test/embedded_test_server/embedded_test_server.h"
#include "testing/gtest/include/gtest/gtest.h"

namespace bhahma::containers {
namespace {

constexpr char kConfig[] =
    "[profile acme-prod]\n"
    "region = us-east-1\n"
    "sso_account_id = 111122223333\n"
    "sso_role_name = Admin\n"
    "bhahma_env = prod\n"
    "\n"
    "[profile acme-dev]\n"
    "region = eu-west-1\n"
    "sso_account_id = 444455556666\n"
    "sso_role_name = Dev\n";

class ContainersBrowserTest : public InProcessBrowserTest {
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
    host_resolver()->AddRule("*", "127.0.0.1");
    ASSERT_TRUE(embedded_test_server()->Start());
    prefs()->SetBoolean(aws::kAwsModeEnabledPref, true);
  }

  Profile* profile() { return browser()->GetProfile(); }
  PrefService* prefs() { return profile()->GetPrefs(); }
  TabStripModel* tabs() { return browser()->GetTabStripModel(); }
  ContainerService* service() {
    return ContainerServiceFactory::GetForProfile(profile());
  }
  GURL Url(const std::string& host, const std::string& path = "/title1.html") {
    return embedded_test_server()->GetURL(host, path);
  }

  content::WebContents* Open(const std::string& aws_profile, const GURL& url) {
    const Container container = service()->EnsureForProfile(aws_profile);
    content::WebContents* contents =
        service()->OpenTab(browser(), container.id, url);
    EXPECT_TRUE(contents);
    EXPECT_TRUE(content::WaitForLoadStop(contents));
    return contents;
  }
  static std::optional<std::string> Id(content::WebContents* contents) {
    return ContainerIdForContents(contents);
  }
  static std::string Cookies(content::WebContents* contents) {
    return content::EvalJs(contents, "document.cookie").ExtractString();
  }
  // Waits for a tab to be added after `count` and returns it, loaded.
  content::WebContents* WaitForNewTab(int count) {
    EXPECT_TRUE(base::test::RunUntil([&] { return tabs()->count() > count; }));
    content::WebContents* contents = tabs()->GetWebContentsAt(count);
    EXPECT_TRUE(content::WaitForLoadStop(contents));
    return contents;
  }

  base::ScopedTempDir config_dir_;
};

IN_PROC_BROWSER_TEST_F(ContainersBrowserTest, OffMeansNoService) {
  prefs()->SetBoolean(aws::kAwsModeEnabledPref, false);
  EXPECT_FALSE(service());
  EXPECT_FALSE(ContainerServiceFactory::GetForProfile(
      profile()->GetPrimaryOTRProfile(/*create_if_needed=*/true)));
}

IN_PROC_BROWSER_TEST_F(ContainersBrowserTest, IdsAreNeverReused) {
  EXPECT_EQ(service()->EnsureForProfile("acme-prod").id, "c1");
  EXPECT_EQ(service()->EnsureForProfile("acme-dev").id, "c2");
  EXPECT_EQ(service()->EnsureForProfile("acme-prod").id, "c1");
  // Deleting c2 (CONT-T10 does this) must not hand its partition out again.
  prefs()->SetList(aws::kContainersPref,
                   base::ListValue().Append(base::DictValue()
                                                .Set("id", "c1")
                                                .Set("profile", "acme-prod")
                                                .Set("color", "")));
  EXPECT_EQ(service()->EnsureForProfile("other").id, "c3");
}

// AC1: a cookie set in container A is not visible in container B or in a
// normal tab.
IN_PROC_BROWSER_TEST_F(ContainersBrowserTest, CookiesAreIsolated) {
  const GURL url = Url("console.aws.amazon.com");
  content::WebContents* a = Open("acme-prod", url);
  ASSERT_TRUE(content::ExecJs(a, "document.cookie = 'who=a; path=/'"));
  EXPECT_EQ(Cookies(a), "who=a");

  content::WebContents* b = Open("acme-dev", url);
  EXPECT_EQ(Cookies(b), "");
  // Ctrl+T while a container tab is active opens a normal tab.
  ASSERT_EQ(tabs()->GetActiveWebContents(), b);
  chrome::ExecuteCommand(browser(), IDC_NEW_TAB);
  content::WebContents* normal = tabs()->GetActiveWebContents();
  ASSERT_NE(normal, b);
  ASSERT_TRUE(content::NavigateToURL(normal, url));
  EXPECT_FALSE(Id(normal));
  EXPECT_EQ(Cookies(normal), "");
  EXPECT_EQ(Id(a), service()->FindForProfile("acme-prod")->id);
  EXPECT_EQ(Id(b), service()->FindForProfile("acme-dev")->id);
}

// AC2: window.open (with and without opener) and middle-click stay in the
// container.
IN_PROC_BROWSER_TEST_F(ContainersBrowserTest, LinksStayInContainer) {
  content::WebContents* a = Open("acme-prod", Url("a.test"));
  ASSERT_TRUE(content::ExecJs(a, "document.cookie = 'who=a; path=/'"));
  const std::string id = *Id(a);

  for (const char* features : {"", "noopener"}) {
    SCOPED_TRACE(features);
    const int count = tabs()->count();
    ASSERT_TRUE(content::ExecJs(
        a, content::JsReplace("window.open($1, '_blank', $2)",
                              Url("a.test", "/title2.html"), features)));
    content::WebContents* opened = WaitForNewTab(count);
    EXPECT_EQ(Id(opened), id);
    EXPECT_EQ(Cookies(opened), "who=a");
    EXPECT_TRUE(ContainerTabHelper::FromWebContents(opened));
  }

  const int count = tabs()->count();
  ASSERT_TRUE(content::ExecJs(
      a, content::JsReplace(
             "const l = document.createElement('a'); l.href = $1;"
             "l.textContent = 'x'; document.body.append(l);"
             "l.dispatchEvent(new MouseEvent('click', {button: 1, "
             "bubbles: true, cancelable: true}));",
             Url("b.test"))));
  content::WebContents* middle = WaitForNewTab(count);
  EXPECT_EQ(Id(middle), id);

  // The context menu's "Open link in new tab": OpenURL with the page as the
  // initiator and no source SiteInstance.
  const int before_menu = tabs()->count();
  const GURL link = Url("d.test");
  content::OpenURLParams menu(
      link, content::Referrer(), WindowOpenDisposition::kNewForegroundTab,
      ui::PAGE_TRANSITION_LINK, /*is_renderer_initiated=*/false);
  menu.initiator_origin = a->GetPrimaryMainFrame()->GetLastCommittedOrigin();
  a->OpenURL(menu, /*navigation_handle_callback=*/{});
  content::WebContents* from_menu = WaitForNewTab(before_menu);
  EXPECT_EQ(Id(from_menu), id);
}

// AC3: cross-site navigations stay in the container, and so do reloads.
IN_PROC_BROWSER_TEST_F(ContainersBrowserTest, CrossSiteStaysInContainer) {
  content::WebContents* a = Open("acme-prod", Url("a.test"));
  const std::string id = *Id(a);
  ASSERT_TRUE(content::NavigateToURL(a, Url("b.test")));
  EXPECT_EQ(Id(a), id);
  ASSERT_TRUE(content::NavigateToURLFromRenderer(a, Url("c.test")));
  EXPECT_EQ(Id(a), id);
  a->GetController().Reload(content::ReloadType::NORMAL, false);
  ASSERT_TRUE(content::WaitForLoadStop(a));
  EXPECT_EQ(Id(a), id);
}

// Memory Saver (on by default in Bhahma) discards background tabs. A
// discarded container tab must come back in its container, still signed in.
IN_PROC_BROWSER_TEST_F(ContainersBrowserTest, DiscardKeepsContainer) {
  const GURL url = Url("console.aws.amazon.com");
  content::WebContents* a = Open("acme-prod", url);
  ASSERT_TRUE(content::ExecJs(a, "document.cookie = 'who=a; path=/'"));
  const std::string id = *Id(a);
  const int index = tabs()->GetIndexOfWebContents(a);
  tabs()->ActivateTabAt(0);

  ASSERT_TRUE(resource_coordinator::TabLifecycleUnitExternal::FromWebContents(
                  a)
                  ->DiscardTab(::mojom::LifecycleUnitDiscardReason::URGENT));
  content::WebContents* after = tabs()->GetWebContentsAt(index);
  ASSERT_TRUE(after->WasDiscarded());
  tabs()->ActivateTabAt(index);
  ASSERT_TRUE(content::WaitForLoadStop(after));
  EXPECT_EQ(Id(after), id);
  EXPECT_EQ(Cookies(after), "who=a");
  EXPECT_TRUE(ContainerTabHelper::FromWebContents(after));
}

// GUARD-R1/R3 seam: a container tab of a prod profile gives the console guard
// its context; a dev one is not guarded as prod.
IN_PROC_BROWSER_TEST_F(ContainersBrowserTest, GuardContextFollowsProfile) {
  content::WebContents* prod = Open("acme-prod", Url("a.test"));
  ASSERT_TRUE(base::test::RunUntil(
      [&] { return guardrails::GetConsoleGuardContext(prod) != nullptr; }));
  const guardrails::ConsoleGuardContext* context =
      guardrails::GetConsoleGuardContext(prod);
  EXPECT_EQ(context->env, "prod");
  EXPECT_EQ(context->profile, "acme-prod");
  EXPECT_EQ(context->account_id, "111122223333");
  EXPECT_EQ(context->region, "us-east-1");

  content::WebContents* dev = Open("acme-dev", Url("a.test"));
  ASSERT_TRUE(base::test::RunUntil(
      [&] { return guardrails::GetConsoleGuardContext(dev) != nullptr; }));
  EXPECT_NE(guardrails::GetConsoleGuardContext(dev)->env, "prod");

  // A normal tab has none.
  EXPECT_FALSE(guardrails::GetConsoleGuardContext(
      tabs()->GetWebContentsAt(0)));
}

}  // namespace
}  // namespace bhahma::containers
