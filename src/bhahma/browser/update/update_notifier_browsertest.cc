// Copyright 2026 The Bhahma Authors.
//
// PKG-T5: the update notifier against a local manifest server. No real
// release server is contacted.

#include <atomic>
#include <memory>
#include <string>

#include "base/run_loop.h"
#include "base/test/bind.h"
#include "base/test/run_until.h"
#include "bhahma/browser/update/update_notifier.h"
#include "bhahma/browser/update/update_prefs.h"
#include "chrome/app/chrome_command_ids.h"
#include "chrome/browser/browser_process.h"
#include "chrome/browser/ui/browser.h"
#include "chrome/browser/ui/browser_commands.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/browser/ui/toolbar/app_menu_model.h"
#include "chrome/test/base/in_process_browser_test.h"
#include "components/prefs/pref_service.h"
#include "content/public/test/browser_test.h"
#include "net/http/http_status_code.h"
#include "net/test/embedded_test_server/embedded_test_server.h"
#include "net/test/embedded_test_server/http_request.h"
#include "net/test/embedded_test_server/http_response.h"
#include "ui/base/accelerators/accelerator.h"

namespace bhahma::update {
namespace {

class UpdateNotifierBrowserTest : public InProcessBrowserTest,
                                  public ui::AcceleratorProvider {
 protected:
  void SetUpOnMainThread() override {
    InProcessBrowserTest::SetUpOnMainThread();
    server_.RegisterRequestHandler(base::BindRepeating(
        &UpdateNotifierBrowserTest::Serve, base::Unretained(this)));
    ASSERT_TRUE(server_.Start());
    local_state()->SetString(kManifestUrlPref,
                             server_.GetURL("/manifest.json").spec());
    // A fresh notifier on the test's prefs; its own timer waits 5 minutes.
    UpdateNotifier::SetForTesting(std::make_unique<UpdateNotifier>(
        local_state(), g_browser_process->shared_url_loader_factory()));
  }

  void TearDownOnMainThread() override {
    UpdateNotifier::SetForTesting(nullptr);
    InProcessBrowserTest::TearDownOnMainThread();
  }

  bool GetAcceleratorForCommandId(int, ui::Accelerator*) const override {
    return false;
  }

  PrefService* local_state() { return g_browser_process->local_state(); }
  UpdateNotifier* notifier() { return UpdateNotifier::GetIfExists(); }

  void Check() {
    base::RunLoop loop;
    notifier()->CheckNow(loop.QuitClosure());
    loop.Run();
  }

  bool MenuHasUpdateItem() {
    AppMenuModel model(this, browser());
    model.Init();
    return model.GetIndexOfCommandId(IDC_BHAHMA_UPDATE_AVAILABLE).has_value();
  }

  std::string manifest_;
  std::atomic<int> hits_{0};
  std::atomic<int> redirects_{0};
  net::EmbeddedTestServer& server() { return server_; }

 private:
  std::unique_ptr<net::test_server::HttpResponse> Serve(
      const net::test_server::HttpRequest& request) {
    if (request.relative_url == "/releases/latest/download/update.json") {
      // As GitHub does for latest/download: a redirect to the asset.
      ++redirects_;
      auto response = std::make_unique<net::test_server::BasicHttpResponse>();
      response->set_code(net::HTTP_FOUND);
      response->AddCustomHeader("Location", "/manifest.json");
      return response;
    }
    if (request.relative_url != "/manifest.json") {
      return nullptr;
    }
    ++hits_;
    auto response = std::make_unique<net::test_server::BasicHttpResponse>();
    response->set_content(manifest_);
    response->set_content_type("application/json");
    return response;
  }

  net::EmbeddedTestServer server_;
};

IN_PROC_BROWSER_TEST_F(UpdateNotifierBrowserTest, NewerReleaseShowsMenuItem) {
  const GURL release = GURL("http://127.0.0.1/releases/160.0.9.0");
  manifest_ = R"({"version": "160.0.9.0", "url": ")" + release.spec() + R"("})";
  EXPECT_FALSE(MenuHasUpdateItem());

  Check();
  EXPECT_EQ(hits_, 1);
  std::optional<Manifest> update = notifier()->AvailableUpdate();
  ASSERT_TRUE(update);
  EXPECT_EQ(update->version, "160.0.9.0");
  EXPECT_EQ(GetUpdateMenuTitle(), u"Update available: Bhahma 160.0.9.0");
  EXPECT_TRUE(MenuHasUpdateItem());
  EXPECT_FALSE(local_state()->GetTime(kLastCheckPref).is_null());

  // The item opens the release page; nothing is downloaded.
  const int tabs = browser()->tab_strip_model()->count();
  chrome::ExecuteCommand(browser(), IDC_BHAHMA_UPDATE_AVAILABLE);
  ASSERT_EQ(browser()->tab_strip_model()->count(), tabs + 1);
  EXPECT_EQ(browser()
                ->tab_strip_model()
                ->GetActiveWebContents()
                ->GetVisibleURL(),
            release);
}

IN_PROC_BROWSER_TEST_F(UpdateNotifierBrowserTest, SameOrOlderShowsNothing) {
  manifest_ = R"({"version": "160.0.1.0", "url": "https://r.example/a"})";
  Check();
  EXPECT_EQ(hits_, 1);
  EXPECT_FALSE(notifier()->AvailableUpdate());
  manifest_ = R"({"version": "159.9.9.9", "url": "https://r.example/b"})";
  Check();
  EXPECT_FALSE(notifier()->AvailableUpdate());
  EXPECT_FALSE(MenuHasUpdateItem());
}

IN_PROC_BROWSER_TEST_F(UpdateNotifierBrowserTest, CheckOffMakesNoRequest) {
  manifest_ = R"({"version": "160.0.9.0", "url": "https://r.example/a"})";
  local_state()->SetBoolean(kCheckEnabledPref, false);
  Check();
  EXPECT_EQ(hits_, 0);
  EXPECT_EQ(notifier()->requests_for_testing(), 0);
  EXPECT_FALSE(MenuHasUpdateItem());

  // A result from before the switch was turned off is hidden too.
  local_state()->SetBoolean(kCheckEnabledPref, true);
  Check();
  EXPECT_TRUE(notifier()->AvailableUpdate());
  local_state()->SetBoolean(kCheckEnabledPref, false);
  EXPECT_FALSE(notifier()->AvailableUpdate());
  EXPECT_FALSE(MenuHasUpdateItem());
}

IN_PROC_BROWSER_TEST_F(UpdateNotifierBrowserTest, NoUrlMakesNoRequest) {
  local_state()->SetString(kManifestUrlPref, std::string());
  Check();
  EXPECT_EQ(hits_, 0);
  EXPECT_EQ(notifier()->requests_for_testing(), 0);
}

IN_PROC_BROWSER_TEST_F(UpdateNotifierBrowserTest, BadManifestIsIgnored) {
  manifest_ = R"({"version": "160.0.9.0", "url": "http://r.example/a"})";
  Check();
  EXPECT_FALSE(notifier()->AvailableUpdate());
  manifest_ = "not json";
  Check();
  EXPECT_FALSE(notifier()->AvailableUpdate());
  manifest_ = R"({"version": "v2", "url": "https://r.example/a"})";
  Check();
  EXPECT_FALSE(notifier()->AvailableUpdate());
  EXPECT_EQ(hits_, 3);
}

// PKG-T8: release builds point at GitHub's releases/latest/download URL,
// which answers with a redirect to the newest release's update.json.
IN_PROC_BROWSER_TEST_F(UpdateNotifierBrowserTest, FollowsRedirect) {
  local_state()->SetString(
      kManifestUrlPref,
      server().GetURL("/releases/latest/download/update.json").spec());
  manifest_ = R"({"version": "160.0.9.0", "url": "https://r.example/a"})";
  Check();
  EXPECT_EQ(redirects_, 1);
  EXPECT_EQ(hits_, 1);
  std::optional<Manifest> update = notifier()->AvailableUpdate();
  ASSERT_TRUE(update);
  EXPECT_EQ(update->version, "160.0.9.0");
}

IN_PROC_BROWSER_TEST_F(UpdateNotifierBrowserTest, ParsesManifest) {
  std::optional<Manifest> manifest = ParseManifest(
      R"({"version": "161.0.2.0", "url": "https://r.example/161"})");
  ASSERT_TRUE(manifest);
  EXPECT_EQ(manifest->version, "161.0.2.0");
  EXPECT_EQ(manifest->url, GURL("https://r.example/161"));
  EXPECT_FALSE(ParseManifest(R"({"version": "161.0.2.0"})"));
  EXPECT_FALSE(ParseManifest(R"({"url": "https://r.example/"})"));
  EXPECT_FALSE(
      ParseManifest(R"json({"version": "1", "url": "javascript:alert(1)"})json"));
}

}  // namespace
}  // namespace bhahma::update
