// Copyright 2026 The Bhahma Authors.
//
// CONT-T11: a console opened from the AWS access portal moves to a container
// for its account and role (CONT-R9), and container tabs lead their titles
// with their profile (CONT-R6 AC3). The portal, federation endpoint and
// console are a local HTTPS server; nothing reaches AWS.

#include "bhahma/browser/containers/portal_signin.h"

#include <memory>
#include <string>
#include <vector>

#include "base/environment.h"
#include "base/files/file_util.h"
#include "base/files/scoped_temp_dir.h"
#include "base/strings/escape.h"
#include "base/strings/strcat.h"
#include "base/synchronization/lock.h"
#include "base/test/run_until.h"
#include "base/threading/thread_restrictions.h"
#include "bhahma/browser/aws/aws_mode.h"
#include "bhahma/browser/containers/container_identity.h"
#include "bhahma/browser/containers/container_service.h"
#include "bhahma/browser/ui/views/containers/tab_band.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/test/base/in_process_browser_test.h"
#include "chrome/test/base/ui_test_utils.h"
#include "components/prefs/pref_service.h"
#include "components/tabs/public/tab_interface.h"
#include "content/public/browser/web_contents.h"
#include "content/public/test/browser_test.h"
#include "content/public/test/browser_test_utils.h"
#include "content/public/test/content_mock_cert_verifier.h"
#include "net/base/net_errors.h"
#include "net/base/url_util.h"
#include "net/dns/mock_host_resolver.h"
#include "net/http/http_status_code.h"
#include "net/test/embedded_test_server/embedded_test_server.h"
#include "net/test/embedded_test_server/http_request.h"
#include "net/test/embedded_test_server/http_response.h"
#include "testing/gtest/include/gtest/gtest.h"

namespace bhahma::containers {
namespace {

TEST(PortalSignInTest, ParsesPortalLinks) {
  EXPECT_EQ(PortalRoleFromUrl(GURL("https://d-123.awsapps.com/start/#/console"
                                   "?account_id=111122223333&role_name=Admin")),
            (PortalRole{"111122223333", "Admin"}));
  EXPECT_EQ(PortalRoleFromUrl(GURL("https://x.portal.us-east-1.app.aws/"
                                   "console?account_id=444455556666"
                                   "&role_name=Read_Only")),
            (PortalRole{"444455556666", "Read_Only"}));
  // Not the portal, not https, a bad account, a missing role.
  for (const char* url :
       {"https://awsapps.com.evil.example/#/console?account_id=111122223333"
        "&role_name=Admin",
        "http://d-123.awsapps.com/start/#/console?account_id=111122223333"
        "&role_name=Admin",
        "https://d-123.awsapps.com/start/#/console?account_id=1234"
        "&role_name=Admin",
        "https://d-123.awsapps.com/start/#/console?account_id=111122223333",
        "https://d-123.awsapps.com/start/#/"}) {
    EXPECT_EQ(PortalRoleFromUrl(GURL(url)), std::nullopt) << url;
  }

  EXPECT_TRUE(IsFederationLogin(GURL(
      "https://signin.aws.amazon.com/federation?Action=login&SigninToken=t")));
  EXPECT_TRUE(IsFederationLogin(GURL("https://us-east-1.signin.aws.amazon.com/"
                                     "federation?Action=login&SigninToken=t")));
  for (const char* url :
       {"https://signin.aws.amazon.com/federation?Action=getSigninToken",
        "https://signin.aws.amazon.com/federation?Action=login",
        "https://signin.aws.amazon.com.evil.example/federation?Action=login"
        "&SigninToken=t",
        "http://signin.aws.amazon.com/federation?Action=login&SigninToken=t"}) {
    EXPECT_FALSE(IsFederationLogin(GURL(url))) << url;
  }

  EXPECT_EQ(PortalProfileName({"111122223333", "Admin"}), "111122223333/Admin");
  std::optional<aws::AwsProfile> profile =
      PortalProfileFromName("111122223333/Admin");
  ASSERT_TRUE(profile);
  EXPECT_EQ(profile->account_id, "111122223333");
  EXPECT_EQ(profile->role_name, "Admin");
  EXPECT_FALSE(PortalProfileFromName("acme-prod"));
  EXPECT_FALSE(PortalProfileFromName("1111/Admin"));
}

class PortalSignInBrowserTest : public InProcessBrowserTest {
 protected:
  void SetUp() override {
    {
      base::ScopedAllowBlockingForTesting allow;
      ASSERT_TRUE(dir_.CreateUniqueTempDir());
      const base::FilePath config = dir_.GetPath().AppendASCII("config");
      ASSERT_TRUE(base::WriteFile(config, ""));
      base::Environment::Create()->SetVar("AWS_CONFIG_FILE",
                                          config.AsUTF8Unsafe());
    }
    https_.RegisterRequestHandler(base::BindRepeating(
        &PortalSignInBrowserTest::Handle, base::Unretained(this)));
    ASSERT_TRUE(https_.InitializeAndListen());
    InProcessBrowserTest::SetUp();
  }
  void TearDown() override {
    InProcessBrowserTest::TearDown();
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
    https_.StartAcceptingConnections();
    browser()->GetProfile()->GetPrefs()->SetBoolean(aws::kAwsModeEnabledPref,
                                                    true);
  }

  // Portal console page: sends itself to the federation endpoint, as the
  // real portal does once it has a token. Federation: a token works once,
  // and signs the browser in with a cookie. Console: a plain page.
  std::unique_ptr<net::test_server::HttpResponse> Handle(
      const net::test_server::HttpRequest& request) {
    auto response = std::make_unique<net::test_server::BasicHttpResponse>();
    const GURL url = request.GetURL();
    if (url.path() == "/start/") {
      const GURL login = https_.GetURL("signin.aws.amazon.com", "/federation");
      response->set_content_type("text/html");
      response->set_content(base::StrCat(
          {"<title>Portal</title><script>",
           "if (location.hash.includes('account_id')) {",
           "  const role = new URLSearchParams(location.hash.split('?')[1]);",
           "  location.href = '", login.spec(),
           "?Action=login&SigninToken=tok-' + role.get('account_id') +",
           "      '&Destination=' + encodeURIComponent('",
           https_.GetURL("us-east-1.console.aws.amazon.com", "/console/home")
               .spec(),
           "');", "}</script>"}));
      return response;
    }
    if (url.path() == "/federation") {
      std::string token, destination;
      net::GetValueForKeyInQuery(url, "SigninToken", &token);
      net::GetValueForKeyInQuery(url, "Destination", &destination);
      {
        base::AutoLock lock(lock_);
        tokens_.push_back(token);
      }
      response->set_code(net::HTTP_FOUND);
      response->AddCustomHeader("Location", destination);
      response->AddCustomHeader(
          "Set-Cookie",
          "aws-signed-in=" + token + "; Domain=aws.amazon.com; Path=/");
      return response;
    }
    if (url.path() == "/console/home") {
      // The header shows the account's name, as the console does when the
      // account has one: "name-<account>", from the sign-in cookie.
      std::string name = "unknown";
      if (auto cookie = request.headers.find("Cookie");
          cookie != request.headers.end()) {
        const size_t at = cookie->second.find("tok-");
        if (at != std::string::npos) {
          name = "name-" + cookie->second.substr(at + 4, 12);
        }
      }
      // The first account in the older "Role/user @ name" layout, the
      // second in the current one: "name (1111-2222-3333)" over "Role/user".
      const std::string button =
          name == "name-111122223333"
              ? "Admin/alice @ " + name
              : "<span><span>" + name +
                    " (4444-5555-6666)</span></span><span>ReadOnly/bob</span>";
      response->set_content_type("text/html");
      response->set_content(base::StrCat(
          {"<title>Console Home | us-east-1</title><header><button "
           "data-testid=\"awsc-nav-account-menu-button\">",
           button, "</button></header>"}));
      return response;
    }
    return nullptr;
  }

  GURL PortalConsole(const std::string& account, const std::string& role) {
    return https_.GetURL("d-123.awsapps.com",
                         "/start/#/console?account_id=" + account +
                             "&role_name=" + role);
  }

  TabStripModel* tabs() { return browser()->GetTabStripModel(); }
  ContainerService* service() {
    return ContainerServiceFactory::GetForProfile(browser()->GetProfile());
  }

  // Opens the portal's console link in a new tab, as a click in the portal
  // does, and returns the container tab that ends up on the console.
  content::WebContents* OpenFromPortal(const std::string& account,
                                       const std::string& role) {
    const std::string name = account + "/" + role;
    ui_test_utils::NavigateToURLWithDisposition(
        browser(), PortalConsole(account, role),
        WindowOpenDisposition::kNewForegroundTab,
        ui_test_utils::BROWSER_TEST_NO_WAIT);
    content::WebContents* found = nullptr;
    EXPECT_TRUE(base::test::RunUntil([&] {
      for (int i = 0; i < tabs()->count(); ++i) {
        content::WebContents* contents = tabs()->GetWebContentsAt(i);
        std::optional<Container> container =
            service()->FindForProfile(name);
        if (container && ContainerIdForContents(contents) == container->id &&
            contents->GetLastCommittedURL().path() == "/console/home" &&
            !contents->IsLoading()) {
          found = contents;
          return true;
        }
      }
      return false;
    }));
    return found;
  }

  static std::string Cookies(content::WebContents* contents) {
    return content::EvalJs(contents, "document.cookie").ExtractString();
  }
  std::vector<std::string> Tokens() {
    base::AutoLock lock(lock_);
    return tokens_;
  }

  net::EmbeddedTestServer https_{net::EmbeddedTestServer::TYPE_HTTPS};
  content::ContentMockCertVerifier cert_verifier_;
  base::ScopedTempDir dir_;
  base::Lock lock_;
  std::vector<std::string> tokens_;
};

// AC1-AC3: two roles from the portal, each signed in in its own container;
// the token is used once, in the container; the portal tab closes.
IN_PROC_BROWSER_TEST_F(PortalSignInBrowserTest, PortalConsolesOpenInContainers) {
  const int start_tabs = tabs()->count();
  content::WebContents* admin = OpenFromPortal("111122223333", "Admin");
  ASSERT_TRUE(admin);
  content::WebContents* reader = OpenFromPortal("444455556666", "ReadOnly");
  ASSERT_TRUE(reader);
  EXPECT_NE(ContainerIdForContents(admin), ContainerIdForContents(reader));
  EXPECT_EQ(Cookies(admin), "aws-signed-in=tok-111122223333");
  EXPECT_EQ(Cookies(reader), "aws-signed-in=tok-444455556666");
  EXPECT_EQ(Tokens(), (std::vector<std::string>{"tok-111122223333",
                                                "tok-444455556666"}));
  // The portal tabs closed; only the two consoles were added.
  EXPECT_EQ(tabs()->count(), start_tabs + 2);

  // The identity comes from the portal's account and role.
  std::optional<ContainerIdentity> identity = IdentityForContents(admin);
  ASSERT_TRUE(identity);
  EXPECT_EQ(identity->account_id, "111122223333");
  EXPECT_EQ(identity->role, "Admin");
  EXPECT_EQ(identity->region, "us-east-1");
  EXPECT_NE(identity->band, SK_ColorTRANSPARENT);

  // CONT-R6 AC3: the tab title leads with the account name the console
  // shows, and the region; the page title's own region is dropped.
  ASSERT_TRUE(base::test::RunUntil([&] {
    return service()->FindForProfile("111122223333/Admin")->account_name ==
               "name-111122223333" &&
           service()->FindForProfile("444455556666/ReadOnly")->account_name ==
               "name-444455556666";
  }));
  tabs::TabInterface* admin_tab = tabs::TabInterface::GetFromContents(admin);
  EXPECT_EQ(ContainerTabTitle(admin_tab, u"Console Home | us-east-1"),
            u"name-111122223333 \u00b7 us-east-1 \u00b7 Console Home");
  // A name from settings wins; blank goes back to the account name.
  const std::string admin_id = *ContainerIdForContents(admin);
  ASSERT_TRUE(service()->SetName(admin_id, "DR admin"));
  EXPECT_EQ(ContainerTabTitle(admin_tab, u"Console Home"),
            u"DR admin \u00b7 us-east-1 \u00b7 Console Home");
  ASSERT_TRUE(service()->SetName(admin_id, ""));
  EXPECT_EQ(ContainerTabTitle(admin_tab, u"EC2"),
            u"name-111122223333 \u00b7 us-east-1 \u00b7 EC2");

  // A normal tab on the console is not signed in.
  ASSERT_TRUE(ui_test_utils::NavigateToURLWithDisposition(
      browser(),
      https_.GetURL("us-east-1.console.aws.amazon.com", "/console/home"),
      WindowOpenDisposition::kNewForegroundTab,
      ui_test_utils::BROWSER_TEST_WAIT_FOR_LOAD_STOP));
  content::WebContents* normal = tabs()->GetActiveWebContents();
  EXPECT_FALSE(ContainerIdForContents(normal));
  EXPECT_EQ(Cookies(normal), "");
  EXPECT_EQ(ContainerTabTitle(tabs::TabInterface::GetFromContents(normal),
                              u"Console Home"),
            u"Console Home");
}

// AC4: with AWS mode off, the portal works as in any browser.
IN_PROC_BROWSER_TEST_F(PortalSignInBrowserTest, AwsModeOffLeavesPortalAlone) {
  browser()->GetProfile()->GetPrefs()->SetBoolean(aws::kAwsModeEnabledPref,
                                                  false);
  ui_test_utils::NavigateToURLWithDisposition(
      browser(), PortalConsole("111122223333", "Admin"),
      WindowOpenDisposition::kNewForegroundTab,
      ui_test_utils::BROWSER_TEST_NO_WAIT);
  content::WebContents* tab = tabs()->GetActiveWebContents();
  ASSERT_TRUE(base::test::RunUntil([&] {
    return tab->GetLastCommittedURL().path() == "/console/home" &&
           !tab->IsLoading();
  }));
  EXPECT_FALSE(ContainerIdForContents(tab));
  EXPECT_EQ(Cookies(tab), "aws-signed-in=tok-111122223333");
}

}  // namespace
}  // namespace bhahma::containers
