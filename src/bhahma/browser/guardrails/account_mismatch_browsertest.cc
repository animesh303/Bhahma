// Copyright 2026 The Bhahma Authors.
//
// The container-account mismatch infobar (GUARD-R5, GUARD-T5) on fixture
// console pages: an embedded HTTPS server plays
// https://eu-west-1.console.aws.amazon.com. The AWS config is a temp file
// (AWS_CONFIG_FILE); nothing touches ~/.aws.

#include <memory>
#include <string>

#include "base/environment.h"
#include "base/files/file_util.h"
#include "base/files/scoped_temp_dir.h"
#include "base/functional/bind.h"
#include "base/strings/utf_string_conversions.h"
#include "base/test/run_until.h"
#include "base/threading/thread_restrictions.h"
#include "bhahma/browser/aws/aws_mode.h"
#include "bhahma/browser/containers/container_service.h"
#include "bhahma/browser/containers/container_tab_helper.h"
#include "bhahma/browser/guardrails/account_mismatch.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/test/base/in_process_browser_test.h"
#include "chrome/test/base/ui_test_utils.h"
#include "components/infobars/content/content_infobar_manager.h"
#include "components/infobars/core/confirm_infobar_delegate.h"
#include "components/infobars/core/infobar.h"
#include "components/prefs/pref_service.h"
#include "content/public/browser/web_contents.h"
#include "content/public/test/browser_test.h"
#include "content/public/test/browser_test_utils.h"
#include "content/public/test/content_mock_cert_verifier.h"
#include "net/base/net_errors.h"
#include "net/dns/mock_host_resolver.h"
#include "net/test/embedded_test_server/embedded_test_server.h"
#include "net/test/embedded_test_server/http_request.h"
#include "net/test/embedded_test_server/http_response.h"
#include "testing/gtest/include/gtest/gtest.h"

namespace bhahma::guardrails {
namespace {

using containers::ContainerTabHelper;

constexpr char kConfig[] =
    "[profile acme-dev]\n"
    "region = eu-west-1\n"
    "sso_account_id = 444455556666\n"
    "sso_role_name = Dev\n";

constexpr char kHeader[] =
    "<header><button data-testid=\"awsc-nav-account-menu-button\">"
    "Dev/alice @ %s</button></header>";

std::unique_ptr<net::test_server::HttpResponse> Fixture(
    const net::test_server::HttpRequest& request) {
  std::string body;
  const std::string path(request.GetURL().path());
  auto header = [](const char* account) {
    std::string html = kHeader;
    html.replace(html.find("%s"), 2, account);
    return html;
  };
  if (path == "/ec2/other") {
    body = header("1111-2222-3333");
  } else if (path == "/ec2/same") {
    body = header("4444-5555-6666");
  } else if (path == "/ec2/late") {
    // The console renders its header after load.
    body =
        "<script>setTimeout(() => { document.body.insertAdjacentHTML("
        "'afterbegin', '<button data-testid=\"awsc-nav-account-menu-button\">"
        "Dev/alice @ 111122223333</button>'); }, 300);</script>";
  } else if (path == "/ec2/none") {
    // A 12-digit number outside the header is not an account.
    body = "<p>Instance owner 999988887777</p>";
  } else {
    return nullptr;
  }
  auto response = std::make_unique<net::test_server::BasicHttpResponse>();
  response->set_content_type("text/html");
  response->set_content("<!doctype html><title>Console</title><body>" + body +
                        "</body>");
  return response;
}

class AccountMismatchBrowserTest : public InProcessBrowserTest {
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
    ContainerTabHelper::SetFastAccountChecksForTesting(true);
    InProcessBrowserTest::SetUp();
  }
  void TearDown() override {
    InProcessBrowserTest::TearDown();
    ContainerTabHelper::SetFastAccountChecksForTesting(false);
    base::Environment::Create()->UnSetVar("AWS_CONFIG_FILE");
  }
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
    https_.RegisterRequestHandler(base::BindRepeating(&Fixture));
    ASSERT_TRUE(https_.Start());
    browser()->GetProfile()->GetPrefs()->SetBoolean(aws::kAwsModeEnabledPref,
                                                    true);
  }

  GURL Console(const std::string& path) {
    return https_.GetURL("eu-west-1.console.aws.amazon.com", path);
  }
  content::WebContents* Open(const std::string& path) {
    containers::ContainerService* service =
        containers::ContainerServiceFactory::GetForProfile(
            browser()->GetProfile());
    const containers::Container container =
        service->EnsureForProfile("acme-dev");
    content::WebContents* contents =
        service->OpenTab(browser(), container.id, Console(path));
    EXPECT_TRUE(content::WaitForLoadStop(contents));
    EXPECT_TRUE(base::test::RunUntil([&] {
      return ContainerTabHelper::FromWebContents(contents)->aws_profile();
    }));
    return contents;
  }
  static infobars::InfoBar* Warning(content::WebContents* contents) {
    for (infobars::InfoBar* infobar :
         infobars::ContentInfoBarManager::FromWebContents(contents)
             ->infobars()) {
      if (infobar->delegate()->GetIdentifier() ==
          infobars::InfoBarDelegate::BHAHMA_ACCOUNT_MISMATCH_INFOBAR_DELEGATE) {
        return infobar;
      }
    }
    return nullptr;
  }
  // Waits until the tab has finished looking for the account.
  static void WaitForChecks(content::WebContents* contents) {
    ContainerTabHelper* helper = ContainerTabHelper::FromWebContents(contents);
    ASSERT_TRUE(base::test::RunUntil([&] {
      return helper->account_checks_for_testing() > 0 &&
             !helper->account_check_pending_for_testing();
    }));
  }

  base::ScopedTempDir config_dir_;
  content::ContentMockCertVerifier cert_verifier_;
  net::EmbeddedTestServer https_{net::EmbeddedTestServer::TYPE_HTTPS};
};

IN_PROC_BROWSER_TEST_F(AccountMismatchBrowserTest, OtherAccountWarns) {
  content::WebContents* contents = Open("/ec2/other");
  ASSERT_TRUE(base::test::RunUntil([&] { return Warning(contents); }));
  EXPECT_EQ(Warning(contents)
                ->delegate()
                ->AsConfirmInfoBarDelegate()
                ->GetMessageText(),
            u"This tab is signed in to account 1111-2222-3333, but the "
            u"container is for 4444-5555-6666 (acme-dev).");
  // It goes away when the tab navigates.
  ASSERT_TRUE(content::NavigateToURL(contents, Console("/ec2/same")));
  WaitForChecks(contents);
  EXPECT_FALSE(Warning(contents));
}

IN_PROC_BROWSER_TEST_F(AccountMismatchBrowserTest, SameAccountIsQuiet) {
  content::WebContents* contents = Open("/ec2/same");
  WaitForChecks(contents);
  EXPECT_FALSE(Warning(contents));
}

// The header appears after load; the later checks find it.
IN_PROC_BROWSER_TEST_F(AccountMismatchBrowserTest, LateHeaderWarns) {
  content::WebContents* contents = Open("/ec2/late");
  EXPECT_TRUE(base::test::RunUntil([&] { return Warning(contents); }));
}

// Fail open: no header, no warning, even with account-like numbers.
IN_PROC_BROWSER_TEST_F(AccountMismatchBrowserTest, NoHeaderNoWarning) {
  content::WebContents* contents = Open("/ec2/none");
  ContainerTabHelper* helper = ContainerTabHelper::FromWebContents(contents);
  ASSERT_TRUE(base::test::RunUntil([&] {
    return helper->account_checks_for_testing() == 4 &&
           !helper->account_check_pending_for_testing();
  }));
  EXPECT_FALSE(Warning(contents));
}

TEST(AccountMismatchTest, FormatsAccountIds) {
  EXPECT_EQ(FormatAccountId("111122223333"), "1111-2222-3333");
  EXPECT_EQ(FormatAccountId("1234"), "1234");
}

// CONT-R6 AC3: the header reader finds the account ID and name in the
// console's layouts. The first is the current console, as a user's console
// showed it on 2026-12-12.
using ConsoleHeaderReaderTest = InProcessBrowserTest;
IN_PROC_BROWSER_TEST_F(ConsoleHeaderReaderTest, ReadsNameAndAccount) {
  ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(), GURL("about:blank")));
  content::WebContents* tab =
      browser()->GetTabStripModel()->GetActiveWebContents();
  const struct {
    const char* button;
    const char* account;
    const char* name;
  } kCases[] = {
      {"<span><span>medline-japan-g-k-00061609-iaas-prod (1452-5040-5074)"
       "</span></span><span>QAD_AE_DR_Admin/qd8</span>",
       "145250405074", "medline-japan-g-k-00061609-iaas-prod"},
      {"<span>acme-prod</span><span>(111122223333)</span>"
       "<span>Admin/alice</span>",
       "111122223333", "acme-prod"},
      {"<span>Admin/alice</span><span>acme dev (4444-5555-6666)</span>",
       "444455556666", "acme dev"},
      {"Dev/alice @ acme-alias", "", "acme-alias"},
      {"Dev/alice @ 1111-2222-3333", "111122223333", ""},
      {"<span>Admin/alice</span>", "", ""},
  };
  for (const auto& c : kCases) {
    ASSERT_TRUE(content::ExecJs(
        tab, content::JsReplace(
                 "document.body.innerHTML = '<header><button data-testid="
                 "\"awsc-nav-account-menu-button\">' + $1 + '</button>"
                 "</header>';",
                 c.button)));
    const content::EvalJsResult result =
        content::EvalJs(tab, base::UTF16ToUTF8(kReadConsoleAccountScript));
    ASSERT_TRUE(result.is_ok()) << c.button;
    const base::DictValue& dict = result.ExtractDict();
    EXPECT_EQ(*dict.FindString("account"), c.account) << c.button;
    EXPECT_EQ(*dict.FindString("name"), c.name) << c.button;
  }
}

// The console's markup changes: with no known element, "name (ID)" in the top
// bar is still found, also inside a shadow root; the same text further down
// the page is not.
IN_PROC_BROWSER_TEST_F(ConsoleHeaderReaderTest, FindsNameInTopBar) {
  ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(), GURL("about:blank")));
  content::WebContents* tab =
      browser()->GetTabStripModel()->GetActiveWebContents();
  auto read = [&](const std::string& setup) {
    EXPECT_TRUE(content::ExecJs(tab, setup));
    const content::EvalJsResult result =
        content::EvalJs(tab, base::UTF16ToUTF8(kReadConsoleAccountScript));
    EXPECT_TRUE(result.is_ok());
    const base::DictValue& dict = result.ExtractDict();
    return std::make_pair(*dict.FindString("account"),
                          *dict.FindString("name"));
  };

  EXPECT_EQ(read(R"js(
      document.body.style.margin = '0';
      document.body.innerHTML =
          '<div style="position:absolute;top:8px;right:8px">' +
          '<span>medline-japan-g-k-00061609-iaas-prod</span>' +
          '<span>(1452-5040-5074)</span><div>QAD_AE_DR_Admin/qd8</div></div>';
      )js"),
            std::make_pair(std::string("145250405074"),
                           std::string("medline-japan-g-k-00061609-iaas-prod")));

  EXPECT_EQ(read(R"js(
      document.body.innerHTML = '<div id="host"></div>';
      const shadow = document.getElementById('host').attachShadow({mode: 'open'});
      shadow.innerHTML = '<nav style="position:absolute;top:4px">' +
          '<button>acme-prod (1111-2222-3333)<br>Admin/alice</button></nav>';
      )js"),
            std::make_pair(std::string("111122223333"),
                           std::string("acme-prod")));

  EXPECT_EQ(read(R"js(
      document.body.innerHTML =
          '<p style="position:absolute;top:600px">owner (9999-8888-7777)</p>';
      )js"),
            std::make_pair(std::string(), std::string()));
}

}  // namespace
}  // namespace bhahma::guardrails
