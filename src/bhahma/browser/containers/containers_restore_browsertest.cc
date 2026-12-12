// Copyright 2026 The Bhahma Authors.
//
// Container tabs across a restart and Ctrl+Shift+T (CONT-R4, CONT-T7; hook
// patch 0021). The PRE_ test runs in the same profile as the test after it,
// so the restart is real: session file, prefs and partition on disk.
//
// The AWS config is a fixed file under the system temp dir, written by both
// halves; nothing touches ~/.aws.

#include <optional>
#include <string>

#include "base/environment.h"
#include "base/files/file_path.h"
#include "base/files/file_util.h"
#include "base/test/run_until.h"
#include "base/threading/thread_restrictions.h"
#include "bhahma/browser/aws/aws_mode.h"
#include "bhahma/browser/containers/container_service.h"
#include "bhahma/browser/containers/container_session.h"
#include "bhahma/browser/containers/container_tab_helper.h"
#include "chrome/browser/prefs/session_startup_pref.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_commands.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/test/base/in_process_browser_test.h"
#include "chrome/test/base/ui_test_utils.h"
#include "components/prefs/pref_service.h"
#include "content/public/browser/web_contents.h"
#include "content/public/test/browser_test.h"
#include "content/public/test/browser_test_utils.h"
#include "net/dns/mock_host_resolver.h"
#include "net/test/embedded_test_server/embedded_test_server.h"
#include "testing/gtest/include/gtest/gtest.h"

namespace bhahma::containers {
namespace {

constexpr char kConfig[] =
    "[profile acme-dev]\n"
    "region = eu-west-1\n"
    "sso_account_id = 444455556666\n"
    "sso_role_name = Dev\n";

class ContainersRestoreBrowserTest : public InProcessBrowserTest {
 protected:
  void SetUp() override {
    {
      base::ScopedAllowBlockingForTesting allow;
      base::FilePath temp;
      ASSERT_TRUE(base::GetTempDir(&temp));
      const base::FilePath config =
          temp.AppendASCII("bhahma_containers_restore_test_config");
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
  }

  Profile* profile() { return browser()->GetProfile(); }
  TabStripModel* tabs() { return browser()->GetTabStripModel(); }
  ContainerService* service() {
    return ContainerServiceFactory::GetForProfile(profile());
  }
  GURL Url(const std::string& path = "/title1.html") {
    return embedded_test_server()->GetURL("app.test", path);
  }
  static std::string Cookies(content::WebContents* contents) {
    return content::EvalJs(contents, "document.cookie").ExtractString();
  }
  // The restored tab whose session data names a container, or null.
  content::WebContents* FindContainerTab() {
    for (int i = 0; i < tabs()->count(); ++i) {
      if (SessionContainerId(tabs()->GetWebContentsAt(i))) {
        return tabs()->GetWebContentsAt(i);
      }
    }
    return nullptr;
  }
};

IN_PROC_BROWSER_TEST_F(ContainersRestoreBrowserTest, PRE_RestartKeepsContainer) {
  profile()->GetPrefs()->SetBoolean(aws::kAwsModeEnabledPref, true);
  SessionStartupPref::SetStartupPref(
      profile(), SessionStartupPref(SessionStartupPref::LAST));
  ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(), Url("/title2.html")));

  const Container container = service()->EnsureForProfile("acme-dev");
  content::WebContents* contents =
      service()->OpenTab(browser(), container.id, Url());
  ASSERT_TRUE(contents);
  ASSERT_TRUE(content::WaitForLoadStop(contents));
  ASSERT_EQ(ContainerIdForContents(contents), container.id);
  // A persistent "signed in" cookie, in the container only.
  ASSERT_TRUE(content::ExecJs(
      contents, "document.cookie = 'session=acme; max-age=3600'"));
  ASSERT_EQ(Cookies(contents), "session=acme");
  ASSERT_EQ(Cookies(tabs()->GetWebContentsAt(0)), "");
}

// AC1: after a restart the tab is back in its container, still signed in;
// the normal tab stays normal.
IN_PROC_BROWSER_TEST_F(ContainersRestoreBrowserTest, RestartKeepsContainer) {
  ASSERT_TRUE(service());
  const std::optional<Container> container = service()->FindForProfile("acme-dev");
  ASSERT_TRUE(container);
  ASSERT_TRUE(base::test::RunUntil([&] { return tabs()->count() >= 2; }));

  content::WebContents* restored = FindContainerTab();
  ASSERT_TRUE(restored);
  EXPECT_EQ(SessionContainerId(restored), container->id);
  tabs()->ActivateTabAt(tabs()->GetIndexOfWebContents(restored));
  // The test server has a new port; cookies are per host, so load the page
  // from it. The navigation stays in the tab's partition.
  ASSERT_TRUE(content::NavigateToURL(restored, Url()));
  EXPECT_EQ(ContainerIdForContents(restored), container->id);
  EXPECT_EQ(Cookies(restored), "session=acme");

  for (int i = 0; i < tabs()->count(); ++i) {
    content::WebContents* other = tabs()->GetWebContentsAt(i);
    if (other == restored) {
      continue;
    }
    EXPECT_FALSE(SessionContainerId(other));
    ASSERT_TRUE(content::NavigateToURL(other, Url("/title2.html")));
    EXPECT_FALSE(ContainerIdForContents(other));
    EXPECT_EQ(Cookies(other), "");
  }
}

// Ctrl+Shift+T reopens a closed container tab in its container.
IN_PROC_BROWSER_TEST_F(ContainersRestoreBrowserTest, ReopenClosedTab) {
  profile()->GetPrefs()->SetBoolean(aws::kAwsModeEnabledPref, true);
  const Container container = service()->EnsureForProfile("acme-dev");
  content::WebContents* contents =
      service()->OpenTab(browser(), container.id, Url());
  ASSERT_TRUE(content::WaitForLoadStop(contents));
  ASSERT_TRUE(content::ExecJs(contents, "document.cookie = 'k=v'"));

  const int count = tabs()->count();
  tabs()->CloseWebContentsAt(tabs()->GetIndexOfWebContents(contents),
                             TabCloseTypes::CLOSE_CREATE_HISTORICAL_TAB);
  ASSERT_EQ(tabs()->count(), count - 1);

  ui_test_utils::TabAddedWaiter added(browser());
  chrome::RestoreTab(browser());
  added.Wait();
  content::WebContents* reopened = tabs()->GetActiveWebContents();
  ASSERT_TRUE(content::WaitForLoadStop(reopened));
  EXPECT_EQ(ContainerIdForContents(reopened), container.id);
  EXPECT_EQ(Cookies(reopened), "k=v");
}

// A container deleted, or AWS mode off, before the restore gives a normal
// tab rather than failing.
IN_PROC_BROWSER_TEST_F(ContainersRestoreBrowserTest, UnknownContainerIsNormal) {
  profile()->GetPrefs()->SetBoolean(aws::kAwsModeEnabledPref, true);
  EXPECT_FALSE(SiteInstanceForRestoredTab(
      profile(), {{kSessionExtraDataKey, "c999"}}, Url()));
  const Container container = service()->EnsureForProfile("acme-dev");
  EXPECT_TRUE(SiteInstanceForRestoredTab(
      profile(), {{kSessionExtraDataKey, container.id}}, Url()));
  profile()->GetPrefs()->SetBoolean(aws::kAwsModeEnabledPref, false);
  EXPECT_FALSE(SiteInstanceForRestoredTab(
      profile(), {{kSessionExtraDataKey, container.id}}, Url()));
}

}  // namespace
}  // namespace bhahma::containers
