// Copyright 2026 The Bhahma Authors.
//
// CONT-T8: one-click console sign-in (CONT-R5) with the fake aws.exe and an
// embedded server playing the AWS federation endpoint and the console. The
// AWS config is a temp file; nothing touches ~/.aws or AWS.

#include <memory>
#include <string>
#include <vector>

#include "base/base_paths.h"
#include "base/environment.h"
#include "base/files/file_util.h"
#include "base/files/scoped_temp_dir.h"
#include "base/json/json_reader.h"
#include "base/path_service.h"
#include "base/strings/escape.h"
#include "base/strings/string_split.h"
#include "base/synchronization/lock.h"
#include "base/test/test_future.h"
#include "base/threading/thread_restrictions.h"
#include "bhahma/browser/aws/aws_cli_runner.h"
#include "bhahma/browser/aws/aws_mode.h"
#include "bhahma/browser/containers/console_signin.h"
#include "bhahma/browser/containers/container_service.h"
#include "chrome/browser/history/history_service_factory.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/test/base/in_process_browser_test.h"
#include "chrome/test/base/ui_test_utils.h"
#include "components/history/core/browser/history_service.h"
#include "components/prefs/pref_service.h"
#include "content/public/browser/navigation_controller.h"
#include "content/public/browser/navigation_entry.h"
#include "content/public/browser/web_contents.h"
#include "content/public/test/browser_test.h"
#include "content/public/test/browser_test_utils.h"
#include "net/base/url_util.h"
#include "net/dns/mock_host_resolver.h"
#include "net/test/embedded_test_server/embedded_test_server.h"
#include "net/test/embedded_test_server/http_request.h"
#include "net/test/embedded_test_server/http_response.h"
#include "testing/gtest/include/gtest/gtest.h"

namespace bhahma::containers {
namespace {

constexpr char kConfig[] =
    "[sso-session corp]\n"
    "sso_start_url = https://example.invalid/start\n"
    "sso_region = us-east-1\n"
    "\n"
    "[profile acme-sso]\n"
    "sso_session = corp\n"
    "sso_account_id = 111122223333\n"
    "sso_role_name = Admin\n"
    "region = us-east-1\n"
    "\n"
    "[profile acme-role]\n"
    "role_arn = arn:aws:iam::444455556666:role/Ops\n"
    "source_profile = acme-sso\n"
    "region = eu-west-1\n"
    "\n"
    "[profile keys]\n"
    "aws_access_key_id = AKIAEXAMPLEEXAMPLE\n"
    "aws_secret_access_key = not-a-real-secret\n";

class ConsoleSignInBrowserTest : public InProcessBrowserTest {
 protected:
  void SetUp() override {
    {
      base::ScopedAllowBlockingForTesting allow;
      ASSERT_TRUE(dir_.CreateUniqueTempDir());
      const base::FilePath config = dir_.GetPath().AppendASCII("config");
      ASSERT_TRUE(base::WriteFile(config, kConfig));
      auto env = base::Environment::Create();
      env->SetVar("AWS_CONFIG_FILE", config.AsUTF8Unsafe());
      // A credentials file Bhahma never reads: the fake CLI lists its
      // profile names (CONT-R2 AC5), one of them in no config section.
      const base::FilePath credentials =
          dir_.GetPath().AppendASCII("credentials");
      ASSERT_TRUE(base::WriteFile(credentials, "placeholder"));
      env->SetVar("AWS_SHARED_CREDENTIALS_FILE", credentials.AsUTF8Unsafe());
      env->SetVar("FAKE_AWS_PROFILES", "acme-sso,acme-role,keys,portal-copied");
      // The fake aws.exe first (out/<cfg>/fake_aws), then out/<cfg> for the
      // component build's DLLs.
      base::FilePath exe_dir;
      ASSERT_TRUE(base::PathService::Get(base::DIR_EXE, &exe_dir));
      std::string path = env->GetVar("PATH").value_or("");
      env->SetVar("PATH",
                  exe_dir.AppendASCII("fake_aws").AsUTF8Unsafe() + ";" +
                      exe_dir.AsUTF8Unsafe() + ";" + path);
      old_path_ = path;
    }
    InProcessBrowserTest::SetUp();
  }
  void TearDown() override {
    InProcessBrowserTest::TearDown();
    auto env = base::Environment::Create();
    env->UnSetVar("AWS_CONFIG_FILE");
    env->UnSetVar("AWS_SHARED_CREDENTIALS_FILE");
    env->UnSetVar("FAKE_AWS_PROFILES");
    env->UnSetVar("FAKE_AWS_SSO_MARKER");
    env->SetVar("PATH", old_path_);
    SetFederationEndpointForTesting(GURL());
  }
  void SetUpOnMainThread() override {
    InProcessBrowserTest::SetUpOnMainThread();
    host_resolver()->AddRule("*", "127.0.0.1");
    embedded_test_server()->RegisterRequestHandler(base::BindRepeating(
        &ConsoleSignInBrowserTest::Handle, base::Unretained(this)));
    ASSERT_TRUE(embedded_test_server()->Start());
    SetFederationEndpointForTesting(
        embedded_test_server()->GetURL("signin.aws.amazon.com", "/federation"));
    browser()->GetProfile()->GetPrefs()->SetBoolean(aws::kAwsModeEnabledPref,
                                                    true);
  }

  // The federation endpoint and the console (runs on the server thread).
  std::unique_ptr<net::test_server::HttpResponse> Handle(
      const net::test_server::HttpRequest& request) {
    auto response = std::make_unique<net::test_server::BasicHttpResponse>();
    const GURL url = request.GetURL();
    if (url.path() == "/federation" &&
        request.method == net::test_server::METHOD_POST) {
      std::string session;
      for (std::string_view pair : base::SplitStringPiece(
               request.content, "&", base::KEEP_WHITESPACE,
               base::SPLIT_WANT_NONEMPTY)) {
        if (pair.starts_with("Session=")) {
          session = base::UnescapeBinaryURLComponent(
              pair.substr(8), base::UnescapeRule::REPLACE_PLUS_WITH_SPACE);
        }
      }
      {
        base::AutoLock lock(lock_);
        sessions_.push_back(session);
      }
      response->set_content_type("application/json");
      response->set_content(R"({"SigninToken": "tok-42"})");
      return response;
    }
    if (url.path() == "/federation") {
      std::string action, token, destination;
      net::GetValueForKeyInQuery(url, "Action", &action);
      net::GetValueForKeyInQuery(url, "SigninToken", &token);
      net::GetValueForKeyInQuery(url, "Destination", &destination);
      if (action != "login" || token != "tok-42") {
        response->set_code(net::HTTP_BAD_REQUEST);
        return response;
      }
      response->set_code(net::HTTP_FOUND);
      response->AddCustomHeader("Location", destination);
      response->AddCustomHeader(
          "Set-Cookie", "aws-creds=signed-in; Domain=aws.amazon.com; Path=/");
      return response;
    }
    if (url.path() == "/console/home") {
      response->set_content_type("text/html");
      response->set_content("<title>console</title>");
      return response;
    }
    return nullptr;
  }

  GURL Console() {
    return embedded_test_server()->GetURL("us-east-1.console.aws.amazon.com",
                                          "/console/home");
  }

  SignInResult SignIn(const std::string& profile,
                      ConfirmSsoLoginCallback confirm = {}) {
    base::test::TestFuture<SignInResult> future;
    OpenConsole(browser(), profile, std::move(confirm), future.GetCallback(),
                Console());
    return future.Take();
  }

  static std::string Cookies(content::WebContents* contents) {
    return content::EvalJs(contents, "document.cookie").ExtractString();
  }

  std::vector<std::string> Sessions() {
    base::AutoLock lock(lock_);
    return sessions_;
  }

  base::ScopedTempDir dir_;
  std::string old_path_;
  base::Lock lock_;
  std::vector<std::string> sessions_;
};

// AC1 (SSO): the console opens signed in, in the profile's container only.
IN_PROC_BROWSER_TEST_F(ConsoleSignInBrowserTest, SsoProfileSignsIn) {
  SignInResult result = SignIn("acme-sso");
  ASSERT_EQ(result.error, SignInError::kNone) << result.message;
  content::WebContents* tab = result.tab;
  ASSERT_TRUE(content::WaitForLoadStop(tab));
  EXPECT_EQ(tab->GetLastCommittedURL(), Console());
  ContainerService* service =
      ContainerServiceFactory::GetForProfile(browser()->GetProfile());
  EXPECT_EQ(ContainerIdForContents(tab),
            service->FindForProfile("acme-sso")->id);
  EXPECT_EQ(Cookies(tab), "aws-creds=signed-in");

  // The federation endpoint got the CLI's temporary credentials.
  ASSERT_EQ(Sessions().size(), 1u);
  std::optional<base::DictValue> session =
      base::JSONReader::ReadDict(Sessions()[0], base::JSON_PARSE_RFC);
  ASSERT_TRUE(session);
  EXPECT_EQ(*session->FindString("sessionId"), "ASIAFAKE");
  EXPECT_EQ(*session->FindString("sessionToken"), "fake-token-acme-sso");

  // A normal tab on the console is not signed in.
  ASSERT_TRUE(ui_test_utils::NavigateToURLWithDisposition(
      browser(), Console(), WindowOpenDisposition::kNewForegroundTab,
      ui_test_utils::BROWSER_TEST_WAIT_FOR_LOAD_STOP));
  EXPECT_EQ(Cookies(browser()->GetTabStripModel()->GetActiveWebContents()),
            "");
}

// AC1 (assume-role).
IN_PROC_BROWSER_TEST_F(ConsoleSignInBrowserTest, AssumeRoleProfileSignsIn) {
  SignInResult result = SignIn("acme-role");
  ASSERT_EQ(result.error, SignInError::kNone) << result.message;
  ASSERT_TRUE(content::WaitForLoadStop(result.tab));
  EXPECT_EQ(Cookies(result.tab), "aws-creds=signed-in");
  ContainerService* service =
      ContainerServiceFactory::GetForProfile(browser()->GetProfile());
  EXPECT_EQ(ContainerIdForContents(result.tab),
            service->FindForProfile("acme-role")->id);
}

// CONT-R2 AC5: a profile only in the credentials file (as copied from the
// AWS access portal) is found through the CLI and signs in to its container.
IN_PROC_BROWSER_TEST_F(ConsoleSignInBrowserTest, CredentialsFileProfileSignsIn) {
  SignInResult result = SignIn("portal-copied");
  ASSERT_EQ(result.error, SignInError::kNone) << result.message;
  ASSERT_TRUE(content::WaitForLoadStop(result.tab));
  EXPECT_EQ(Cookies(result.tab), "aws-creds=signed-in");
  ContainerService* service =
      ContainerServiceFactory::GetForProfile(browser()->GetProfile());
  EXPECT_EQ(ContainerIdForContents(result.tab),
            service->FindForProfile("portal-copied")->id);
  ASSERT_EQ(Sessions().size(), 1u);
  std::optional<base::DictValue> session =
      base::JSONReader::ReadDict(Sessions()[0], base::JSON_PARSE_RFC);
  ASSERT_TRUE(session);
  EXPECT_EQ(*session->FindString("sessionToken"), "fake-token-portal-copied");
}

// AC2: an expired SSO session offers aws sso login, then retries once.
IN_PROC_BROWSER_TEST_F(ConsoleSignInBrowserTest, ExpiredSsoRunsLoginAndRetries) {
  const base::FilePath marker = dir_.GetPath().AppendASCII("sso-ok");
  base::Environment::Create()->SetVar("FAKE_AWS_SSO_MARKER",
                                      marker.AsUTF8Unsafe());
  std::string asked;
  SignInResult result = SignIn(
      "acme-sso", base::BindOnce(
                      [](std::string* asked, const std::string& profile,
                         base::OnceCallback<void(bool)> answer) {
                        *asked = profile;
                        std::move(answer).Run(true);
                      },
                      &asked));
  EXPECT_EQ(asked, "acme-sso");
  ASSERT_EQ(result.error, SignInError::kNone) << result.message;
  base::ScopedAllowBlockingForTesting allow;
  EXPECT_TRUE(base::PathExists(marker));
}

IN_PROC_BROWSER_TEST_F(ConsoleSignInBrowserTest, ExpiredSsoDeclined) {
  base::Environment::Create()->SetVar(
      "FAKE_AWS_SSO_MARKER",
      dir_.GetPath().AppendASCII("sso-ok").AsUTF8Unsafe());
  const int tabs = browser()->GetTabStripModel()->count();
  SignInResult result = SignIn(
      "acme-sso", base::BindOnce([](const std::string&,
                                    base::OnceCallback<void(bool)> answer) {
        std::move(answer).Run(false);
      }));
  EXPECT_EQ(result.error, SignInError::kSsoExpired);
  EXPECT_EQ(browser()->GetTabStripModel()->count(), tabs);
  EXPECT_TRUE(Sessions().empty());
}

// AC4: static keys get a clear message, and no credentials are exported.
IN_PROC_BROWSER_TEST_F(ConsoleSignInBrowserTest, StaticKeysNotSupported) {
  // Load the profiles first: listing their names runs the CLI once.
  EXPECT_EQ(SignIn("not-a-profile").error, SignInError::kUnknownProfile);
  const int launches = aws::AwsCliRunner::launch_count_for_testing();
  SignInResult result = SignIn("keys");
  EXPECT_EQ(result.error, SignInError::kStaticKeys);
  EXPECT_NE(result.message.find("long-term"), std::string::npos);
  EXPECT_EQ(aws::AwsCliRunner::launch_count_for_testing(), launches);
  EXPECT_TRUE(Sessions().empty());
}

IN_PROC_BROWSER_TEST_F(ConsoleSignInBrowserTest, OffAndUnknown) {
  EXPECT_EQ(SignIn("nope").error, SignInError::kUnknownProfile);
  browser()->GetProfile()->GetPrefs()->SetBoolean(aws::kAwsModeEnabledPref,
                                                  false);
  EXPECT_EQ(SignIn("acme-sso").error, SignInError::kAwsModeOff);
}

// AC3: neither the sign-in token nor the federation URL reaches history or
// the tab's navigation entries.
IN_PROC_BROWSER_TEST_F(ConsoleSignInBrowserTest, NoTokenInHistoryOrTabs) {
  SignInResult result = SignIn("acme-sso");
  ASSERT_EQ(result.error, SignInError::kNone) << result.message;
  ASSERT_TRUE(content::WaitForLoadStop(result.tab));

  content::NavigationController& controller = result.tab->GetController();
  for (int i = 0; i < controller.GetEntryCount(); ++i) {
    content::NavigationEntry* entry = controller.GetEntryAtIndex(i);
    for (const GURL& url :
         {entry->GetURL(), entry->GetOriginalRequestURL(),
          entry->GetVirtualURL()}) {
      EXPECT_EQ(url.spec().find("federation"), std::string::npos) << url;
      EXPECT_EQ(url.spec().find("tok-42"), std::string::npos) << url;
    }
    for (const GURL& url : entry->GetRedirectChain()) {
      EXPECT_EQ(url.spec().find("federation"), std::string::npos) << url;
    }
  }

  history::HistoryService* history = HistoryServiceFactory::GetForProfile(
      browser()->GetProfile(), ServiceAccessType::EXPLICIT_ACCESS);
  ui_test_utils::WaitForHistoryToLoad(history);
  ui_test_utils::HistoryEnumerator enumerator(browser()->GetProfile());
  bool saw_console = false;
  for (const GURL& url : enumerator.urls()) {
    EXPECT_EQ(url.spec().find("federation"), std::string::npos) << url;
    EXPECT_EQ(url.spec().find("tok-42"), std::string::npos) << url;
    saw_console |= url == Console();
  }
  EXPECT_TRUE(saw_console);
}

}  // namespace
}  // namespace bhahma::containers
