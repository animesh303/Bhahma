// Copyright 2026 The Bhahma Authors.
//
// bhahma://settings/aws (CONT-R7, CONT-T10; GUARD-R1 rules). The page is
// loaded for real; the actions go through the page's Mojo interface from a
// test-side remote. The AWS config is a fixed file under the system temp dir
// (the PRE_ test shares it); nothing touches ~/.aws.

#include <optional>
#include <string>

#include "base/environment.h"
#include "base/files/file_path.h"
#include "base/files/file_util.h"
#include "base/test/run_until.h"
#include "base/test/test_future.h"
#include "base/threading/thread_restrictions.h"
#include "bhahma/browser/aws/aws_mode.h"
#include "bhahma/browser/containers/container_service.h"
#include "bhahma/browser/containers/container_tab_helper.h"
#include "bhahma/browser/guardrails/env_rules.h"
#include "bhahma/browser/ui/webui/aws_settings/aws_settings.mojom.h"
#include "bhahma/browser/ui/webui/aws_settings/aws_settings_handler.h"
#include "bhahma/components/aws/env_classifier.h"
#include "bhahma/components/url/bhahma_scheme.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/test/base/in_process_browser_test.h"
#include "chrome/test/base/ui_test_utils.h"
#include "components/prefs/pref_service.h"
#include "content/public/browser/storage_partition.h"
#include "content/public/browser/web_contents.h"
#include "content/public/test/browser_test.h"
#include "content/public/test/browser_test_utils.h"
#include "mojo/public/cpp/bindings/remote.h"
#include "net/dns/mock_host_resolver.h"
#include "net/test/embedded_test_server/embedded_test_server.h"
#include "testing/gtest/include/gtest/gtest.h"
#include "url/gurl.h"

namespace bhahma {
namespace {

using aws_settings::mojom::EnvRule;
using aws_settings::mojom::EnvRulePtr;
using aws_settings::mojom::PageHandler;
using aws_settings::mojom::StatePtr;
using containers::Container;
using containers::ContainerService;
using containers::ContainerServiceFactory;

constexpr char kConfig[] =
    "[profile acme-dev]\n"
    "region = eu-west-1\n"
    "sso_account_id = 444455556666\n"
    "sso_role_name = Dev\n"
    "[profile shop-live]\n"
    "region = us-east-1\n"
    "sso_account_id = 111122223333\n"
    "sso_role_name = Admin\n"
    "[profile keys]\n"
    "aws_access_key_id = AKIAEXAMPLE\n";

class AwsSettingsBrowserTest : public InProcessBrowserTest {
 protected:
  void SetUp() override {
    {
      base::ScopedAllowBlockingForTesting allow;
      base::FilePath temp;
      ASSERT_TRUE(base::GetTempDir(&temp));
      const base::FilePath config =
          temp.AppendASCII("bhahma_aws_settings_test_config");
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
  void TearDownOnMainThread() override {
    // The handler observes the profile's AwsProfileService: it must go
    // before the profile does, not in the fixture's destructor (that was a
    // use-after-free that hung or crashed ListsPortalContainers at random).
    handler_.reset();
    remote_.reset();
    InProcessBrowserTest::TearDownOnMainThread();
  }

  Profile* profile() { return browser()->GetProfile(); }
  PrefService* prefs() { return profile()->GetPrefs(); }
  TabStripModel* tabs() { return browser()->GetTabStripModel(); }
  ContainerService* service() {
    return ContainerServiceFactory::GetForProfile(profile());
  }
  GURL Url() { return embedded_test_server()->GetURL("app.test", "/title1.html"); }

  // A handler bound to a test-side remote, as the page binds it.
  void Bind() {
    handler_ = std::make_unique<AwsSettingsHandler>(
        profile(), tabs()->GetActiveWebContents(),
        remote_.BindNewPipeAndPassReceiver());
  }
  StatePtr State() {
    base::test::TestFuture<StatePtr> future;
    remote_->GetState(future.GetCallback());
    return future.Take();
  }
  const aws_settings::mojom::Profile* Find(const StatePtr& state,
                                           const std::string& name) {
    for (const auto& item : state->profiles) {
      if (item->name == name) {
        return item.get();
      }
    }
    return nullptr;
  }
  content::WebContents* OpenContainerTab(const std::string& aws_profile) {
    const Container container = service()->EnsureForProfile(aws_profile);
    content::WebContents* contents =
        service()->OpenTab(browser(), container.id, Url());
    EXPECT_TRUE(content::WaitForLoadStop(contents));
    return contents;
  }
  static std::string Cookies(content::WebContents* contents) {
    return content::EvalJs(contents, "document.cookie").ExtractString();
  }

  mojo::Remote<PageHandler> remote_;
  std::unique_ptr<AwsSettingsHandler> handler_;
};

// The page loads at bhahma://settings/aws and lists every profile; static
// keys cannot sign in.
IN_PROC_BROWSER_TEST_F(AwsSettingsBrowserTest, PageListsProfiles) {
  service()->EnsureForProfile("acme-dev");
  ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(), GURL(kSettingsAwsURL)));
  content::WebContents* page = tabs()->GetActiveWebContents();
  ASSERT_TRUE(base::test::RunUntil([&] {
    return content::EvalJs(page, "document.body.dataset.ready === 'true'")
        .ExtractBool();
  }));
  EXPECT_EQ(3, content::EvalJs(page, "document.querySelectorAll("
                                     "'#profiles li').length"));
  EXPECT_EQ("acme-dev",
            content::EvalJs(page, "document.querySelector("
                                  "'#profiles li[data-container]')"
                                  ".dataset.profile"));
  EXPECT_EQ(true, content::EvalJs(page, "document.querySelector("
                                        "'li[data-profile=keys] .sign-in')"
                                        ".hidden"));
  EXPECT_EQ(false, content::EvalJs(page, "document.getElementById('on')"
                                         ".hidden"));
}

IN_PROC_BROWSER_TEST_F(AwsSettingsBrowserTest, OffShowsHowToTurnOn) {
  prefs()->SetBoolean(aws::kAwsModeEnabledPref, false);
  ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(), GURL(kSettingsAwsURL)));
  content::WebContents* page = tabs()->GetActiveWebContents();
  ASSERT_TRUE(base::test::RunUntil([&] {
    return content::EvalJs(page, "document.body.dataset.ready === 'true'")
        .ExtractBool();
  }));
  EXPECT_EQ(false, content::EvalJs(page, "document.getElementById('off')"
                                         ".hidden"));
}

// Open tab makes the container on first use and opens it at the console.
IN_PROC_BROWSER_TEST_F(AwsSettingsBrowserTest, OpenTabCreatesContainer) {
  Bind();
  EXPECT_TRUE(Find(State(), "acme-dev")->container_id.empty());
  const int count = tabs()->count();
  base::test::TestFuture<StatePtr> opened;
  remote_->OpenTab("acme-dev", opened.GetCallback());
  StatePtr state = opened.Take();
  const std::string id = Find(state, "acme-dev")->container_id;
  ASSERT_FALSE(id.empty());
  ASSERT_EQ(tabs()->count(), count + 1);
  content::WebContents* tab = tabs()->GetWebContentsAt(count);
  EXPECT_EQ(containers::ContainerTabHelper::FromWebContents(tab)->container_id(),
            id);
  EXPECT_EQ(tab->GetVisibleURL().host(), "eu-west-1.console.aws.amazon.com");

  // Unknown profiles do nothing.
  base::test::TestFuture<StatePtr> unknown;
  remote_->OpenTab("nobody", unknown.GetCallback());
  EXPECT_TRUE(unknown.Wait());
  EXPECT_EQ(tabs()->count(), count + 1);
}

// Colour: one of the names or automatic; open tabs pick it up.
IN_PROC_BROWSER_TEST_F(AwsSettingsBrowserTest, SetColour) {
  content::WebContents* tab = OpenContainerTab("acme-dev");
  const std::string id = *containers::ContainerIdForContents(tab);
  Bind();
  base::test::TestFuture<StatePtr> set;
  remote_->SetColor(id, "orange", set.GetCallback());
  EXPECT_EQ(Find(set.Take(), "acme-dev")->color, "orange");
  EXPECT_EQ(containers::ContainerTabHelper::FromWebContents(tab)
                ->container_color(),
            "orange");

  base::test::TestFuture<StatePtr> bad;
  remote_->SetColor(id, "chartreuse", bad.GetCallback());
  EXPECT_EQ(Find(bad.Take(), "acme-dev")->color, "orange");

  base::test::TestFuture<StatePtr> automatic;
  remote_->SetColor(id, "", automatic.GetCallback());
  EXPECT_EQ(Find(automatic.Take(), "acme-dev")->color, "");
}

// CONT-R6 AC3 / CONT-R7: a container can be named; its tabs use the name,
// and a blank name goes back to the account name or profile.
IN_PROC_BROWSER_TEST_F(AwsSettingsBrowserTest, SetName) {
  content::WebContents* tab = OpenContainerTab("acme-dev");
  const std::string id = *containers::ContainerIdForContents(tab);
  Bind();
  base::test::TestFuture<StatePtr> set;
  remote_->SetName(id, "  Disaster\nrecovery  ", set.GetCallback());
  EXPECT_EQ(Find(set.Take(), "acme-dev")->container_name, "Disaster recovery");
  EXPECT_EQ(containers::ContainerTabHelper::FromWebContents(tab)
                ->container_label(),
            "Disaster recovery");

  base::test::TestFuture<StatePtr> cleared;
  remote_->SetName(id, "", cleared.GetCallback());
  EXPECT_EQ(Find(cleared.Take(), "acme-dev")->container_name, "");
  EXPECT_EQ(containers::ContainerTabHelper::FromWebContents(tab)
                ->container_label(),
            "");
}

// CONT-R9: a container opened from the access portal is listed like a
// profile (no CLI sign-in), not as an orphan.
IN_PROC_BROWSER_TEST_F(AwsSettingsBrowserTest, ListsPortalContainers) {
  containers::ContainerServiceFactory::GetForProfile(browser()->GetProfile())
      ->EnsureForProfile("111122223333/Admin");
  Bind();
  base::test::TestFuture<StatePtr> state;
  remote_->GetState(state.GetCallback());
  StatePtr result = state.Take();
  const auto* portal = Find(result, "111122223333/Admin");
  ASSERT_TRUE(portal);
  EXPECT_EQ(portal->account_id, "111122223333");
  EXPECT_EQ(portal->role, "Admin");
  EXPECT_FALSE(portal->can_sign_in);
  EXPECT_FALSE(portal->container_id.empty());
  EXPECT_TRUE(result->orphans.empty());
}

// Clear data signs the container out and keeps it.
IN_PROC_BROWSER_TEST_F(AwsSettingsBrowserTest, ClearDataSignsOut) {
  content::WebContents* tab = OpenContainerTab("acme-dev");
  ASSERT_TRUE(content::ExecJs(tab, "document.cookie = 'session=1'"));
  const std::string id = *containers::ContainerIdForContents(tab);
  Bind();
  base::test::TestFuture<StatePtr> cleared;
  remote_->ClearData(id, cleared.GetCallback());
  EXPECT_EQ(Find(cleared.Take(), "acme-dev")->container_id, id);
  ASSERT_TRUE(content::NavigateToURL(tab, Url()));
  EXPECT_EQ(Cookies(tab), "");
}

// GUARD-R1: rules from the page classify profiles; bad patterns are
// dropped.
IN_PROC_BROWSER_TEST_F(AwsSettingsBrowserTest, EnvRules) {
  content::WebContents* tab = OpenContainerTab("acme-dev");
  Bind();
  std::vector<EnvRulePtr> rules;
  rules.push_back(EnvRule::New("^acme-", "prod", true));
  rules.push_back(EnvRule::New("([", "staging", true));
  base::test::TestFuture<StatePtr> saved;
  remote_->SetEnvRules(std::move(rules), saved.GetCallback());
  StatePtr state = saved.Take();
  ASSERT_EQ(state->rules.size(), 1u);
  EXPECT_EQ(state->rules[0]->pattern, "^acme-");
  EXPECT_EQ(Find(state, "acme-dev")->env, "prod");
  // The open tab follows.
  EXPECT_EQ(containers::ContainerTabHelper::FromWebContents(tab)->env(),
            aws::AwsEnv::kProd);
}

// AC1, first half: deleting closes the tabs, clears the data and queues the
// partition directory for removal at the next start.
IN_PROC_BROWSER_TEST_F(AwsSettingsBrowserTest, PRE_DeleteRemovesPartition) {
  content::WebContents* keep_tab = OpenContainerTab("shop-live");
  content::WebContents* tab = OpenContainerTab("acme-dev");
  ASSERT_TRUE(content::ExecJs(tab, "document.cookie = 'session=1'"));
  ASSERT_TRUE(content::ExecJs(keep_tab, "document.cookie = 'keep=1'"));
  const std::string id = *containers::ContainerIdForContents(tab);
  const base::FilePath path =
      profile()->GetStoragePartition(service()->PartitionConfig(id))->GetPath();
  const base::FilePath keep_path =
      keep_tab->GetPrimaryMainFrame()->GetStoragePartition()->GetPath();
  ASSERT_NE(path, keep_path);
  {
    // Tell the second half which directories to look at.
    base::ScopedAllowBlockingForTesting allow;
    ASSERT_TRUE(base::PathExists(path));
    ASSERT_TRUE(base::WriteFile(
        profile()->GetPath().AppendASCII("bhahma_test_paths"),
        path.AsUTF8Unsafe() + "\n" + keep_path.AsUTF8Unsafe()));
  }

  Bind();
  const int count = tabs()->count();
  base::test::TestFuture<StatePtr> deleted;
  remote_->DeleteContainer(id, deleted.GetCallback());
  StatePtr state = deleted.Take();
  EXPECT_TRUE(Find(state, "acme-dev")->container_id.empty());
  EXPECT_FALSE(service()->Find(id));
  EXPECT_EQ(tabs()->count(), count - 1);
  EXPECT_EQ(prefs()->GetList(aws::kContainersPendingDeletePref).size(), 1u);
  // A new container for the profile gets a new id and none of the old data.
  content::WebContents* again = OpenContainerTab("acme-dev");
  EXPECT_NE(containers::ContainerIdForContents(again), id);
  EXPECT_EQ(Cookies(again), "");
}

// AC1, second half: after the restart the directory is gone; the other
// container's is not.
IN_PROC_BROWSER_TEST_F(AwsSettingsBrowserTest, DeleteRemovesPartition) {
  std::string paths;
  {
    base::ScopedAllowBlockingForTesting allow;
    ASSERT_TRUE(base::ReadFileToString(
        profile()->GetPath().AppendASCII("bhahma_test_paths"), &paths));
  }
  const size_t newline = paths.find('\n');
  ASSERT_NE(newline, std::string::npos);
  const base::FilePath deleted =
      base::FilePath::FromUTF8Unsafe(paths.substr(0, newline));
  const base::FilePath kept =
      base::FilePath::FromUTF8Unsafe(paths.substr(newline + 1));
  EXPECT_TRUE(prefs()->GetList(aws::kContainersPendingDeletePref).empty());
  EXPECT_TRUE(base::test::RunUntil([&] {
    base::ScopedAllowBlockingForTesting allow;
    return !base::PathExists(deleted);
  }));
  base::ScopedAllowBlockingForTesting allow;
  EXPECT_TRUE(base::PathExists(kept));
}

}  // namespace
}  // namespace bhahma
