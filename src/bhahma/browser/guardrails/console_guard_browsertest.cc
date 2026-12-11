// Copyright 2026 The Bhahma Authors.
//
// GUARD-T3: the console guard on a fixture page that mimics the AWS console's
// confirmation dialog (GUARD-R3 AC1, AC2).
//
// The fixture is served over HTTPS by an embedded test server whose
// certificate names *.console.aws.amazon.com, and the test host resolver maps
// every host to 127.0.0.1. So the page is
// https://eu-west-1.console.aws.amazon.com:<port>/ec2/fixture, the
// extension's real match patterns apply, and nothing reaches AWS.

#include <optional>
#include <string>

#include "base/run_loop.h"
#include "base/strings/strcat.h"
#include "base/task/single_thread_task_runner.h"
#include "base/test/run_until.h"
#include "base/time/time.h"
#include "bhahma/browser/aws/aws_mode.h"
#include "bhahma/browser/extensions/component_extensions.h"
#include "bhahma/browser/guardrails/console_guard.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/test/base/in_process_browser_test.h"
#include "chrome/test/base/ui_test_utils.h"
#include "components/prefs/pref_service.h"
#include "content/public/browser/web_contents.h"
#include "content/public/test/browser_test.h"
#include "content/public/test/browser_test_utils.h"
#include "content/public/test/content_mock_cert_verifier.h"
#include "extensions/browser/extension_registry.h"
#include "net/dns/mock_host_resolver.h"
#include "net/test/embedded_test_server/embedded_test_server.h"
#include "net/test/embedded_test_server/http_request.h"
#include "net/test/embedded_test_server/http_response.h"
#include "testing/gtest/include/gtest/gtest.h"

namespace bhahma::guardrails {
namespace {

// Like the console: a page with its own buttons, and confirmation dialogs
// (role=dialog) added on demand with a heading, Cancel and a confirm button.
// openOdd() makes a destructive dialog whose confirm button reads "OK", as
// if the console's markup had changed.
constexpr char kFixture[] = R"(<!doctype html>
<title>EC2 fixture</title>
<body>
<button id=page-stop onclick="document.title='page-stop'">Stop polling</button>
<script>
function openDialog(label) {
  const d = document.createElement('div');
  d.setAttribute('role', 'dialog');
  d.id = 'dlg';
  d.innerHTML = '<h2>Terminate instance?</h2>' +
      '<p>To confirm, type terminate.</p><input id=console-input>' +
      '<button id=cancel>Cancel</button>' +
      '<button id=confirm><span>' + label + '</span></button>';
  d.querySelector('#confirm').addEventListener('click',
      () => { document.title = 'confirmed'; });
  document.body.append(d);
}
function openOdd() {
  const d = document.createElement('div');
  d.setAttribute('role', 'dialog');
  d.id = 'odd';
  d.innerHTML = '<h2>Delete bucket?</h2>' +
      '<button id=odd-cancel>Cancel</button><button id=odd-ok>OK</button>';
  d.querySelector('#odd-ok').addEventListener('click',
      () => { document.title = 'odd-confirmed'; });
  document.body.append(d);
}
</script>
</body>)";

constexpr char kGuardOn[] = "document.documentElement.dataset.bhahmaGuard";
constexpr char kBanner[] = "document.querySelector('#dlg bhahma-console-guard')";

ConsoleGuardContext ProdContext() {
  ConsoleGuardContext context;
  context.env = "prod";
  context.profile = "acme-prod";
  context.account_id = "111122223333";
  context.region = "us-east-1";
  return context;
}

class ConsoleGuardrailsBrowserTest : public InProcessBrowserTest {
 protected:
  // The fixture certificate is not from a trusted root: accept it.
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
    net::EmbeddedTestServer::ServerCertificateConfig cert;
    cert.dns_names = {"*.console.aws.amazon.com"};
    https_.SetSSLConfig(cert);
    https_.RegisterRequestHandler(base::BindRepeating(
        [](const net::test_server::HttpRequest& request)
            -> std::unique_ptr<net::test_server::HttpResponse> {
          if (request.GetURL().path() != "/ec2/fixture") {
            return nullptr;
          }
          auto response =
              std::make_unique<net::test_server::BasicHttpResponse>();
          response->set_content_type("text/html");
          response->set_content(kFixture);
          return response;
        }));
    ASSERT_TRUE(https_.Start());
  }

  GURL FixtureUrl() {
    return https_.GetURL("eu-west-1.console.aws.amazon.com", "/ec2/fixture");
  }
  PrefService* prefs() { return browser()->GetProfile()->GetPrefs(); }
  content::WebContents* contents() {
    return browser()->GetTabStripModel()->GetActiveWebContents();
  }
  bool GuardLoaded() {
    return ::extensions::ExtensionRegistry::Get(browser()->GetProfile())
        ->enabled_extensions()
        .Contains(kConsoleGuardExtensionId);
  }
  void TurnOn() {
    prefs()->SetBoolean(aws::kAwsModeEnabledPref, true);
    ASSERT_TRUE(base::test::RunUntil([&] { return GuardLoaded(); }));
  }
  // Runs the message loop for `delay`.
  static void Sleep(base::TimeDelta delay) {
    base::RunLoop run_loop;
    base::SingleThreadTaskRunner::GetCurrentDefault()->PostDelayedTask(
        FROM_HERE, run_loop.QuitClosure(), delay);
    run_loop.Run();
  }
  // Polls `js` (a boolean expression) for up to `tries` x 100 ms.
  bool PollJs(const std::string& js, int tries = 50) {
    for (int i = 0; i < tries; ++i) {
      if (content::EvalJs(contents(), js).ExtractBool()) {
        return true;
      }
      Sleep(base::Milliseconds(100));
    }
    return false;
  }
  // Loads the fixture until the content script has decided (on or off):
  // static content scripts reach renderers asynchronously after the
  // extension loads, so an early load may not get the script.
  void LoadFixture(const std::string& expected) {
    for (int attempt = 0; attempt < 20; ++attempt) {
      ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(), FixtureUrl()));
      if (PollJs(base::StrCat({kGuardOn, " !== undefined"}), 30)) {
        ASSERT_EQ(content::EvalJs(contents(), kGuardOn), expected);
        return;
      }
    }
    FAIL() << "console guard never ran on " << FixtureUrl();
  }
  std::string Title() {
    return content::EvalJs(contents(), "document.title").ExtractString();
  }
  void TypePhrase(const std::string& text) {
    ASSERT_TRUE(content::ExecJs(
        contents(),
        base::StrCat({"const i = ", kBanner,
                      ".shadowRoot.querySelector('input');"
                      "i.value = '",
                      text,
                      "'; i.dispatchEvent(new Event('input'));"})));
  }

  content::ContentMockCertVerifier cert_verifier_;
  net::EmbeddedTestServer https_{net::EmbeddedTestServer::TYPE_HTTPS};
};

// The extension follows AWS mode and the guardrails setting (on by default
// within AWS mode).
IN_PROC_BROWSER_TEST_F(ConsoleGuardrailsBrowserTest, FollowsSettings) {
  EXPECT_FALSE(GuardLoaded());
  EXPECT_TRUE(prefs()->GetBoolean(aws::kConsoleGuardrailsPref));
  TurnOn();
  prefs()->SetBoolean(aws::kConsoleGuardrailsPref, false);
  ASSERT_TRUE(base::test::RunUntil([&] { return !GuardLoaded(); }));
  prefs()->SetBoolean(aws::kConsoleGuardrailsPref, true);
  ASSERT_TRUE(base::test::RunUntil([&] { return GuardLoaded(); }));
  prefs()->SetBoolean(aws::kAwsModeEnabledPref, false);
  ASSERT_TRUE(base::test::RunUntil([&] { return !GuardLoaded(); }));
}

// AC1: in a prod tab the destructive dialog gets a banner naming the account,
// profile and region, and its confirm button stays disabled until the
// profile name is typed. Clicks are blocked even if the page re-enables it.
IN_PROC_BROWSER_TEST_F(ConsoleGuardrailsBrowserTest, ProdDialogNeedsPhrase) {
  TurnOn();
  SetConsoleGuardContext(contents(), ProdContext());
  LoadFixture("on");

  ASSERT_TRUE(content::ExecJs(contents(), "openDialog('Terminate')"));
  ASSERT_TRUE(PollJs(base::StrCat({kBanner, " !== null"})));
  const std::string banner =
      content::EvalJs(contents(),
                      base::StrCat({kBanner, ".shadowRoot.textContent"}))
          .ExtractString();
  EXPECT_NE(banner.find("111122223333"), std::string::npos) << banner;
  EXPECT_NE(banner.find("acme-prod"), std::string::npos) << banner;
  // The region of the page, from its host name.
  EXPECT_NE(banner.find("eu-west-1"), std::string::npos) << banner;
  EXPECT_EQ(content::EvalJs(contents(),
                            "document.getElementById('confirm').disabled"),
            true);
  // Cancel and the page's own buttons are left alone.
  EXPECT_EQ(content::EvalJs(contents(),
                            "document.getElementById('cancel').disabled"),
            false);
  ASSERT_TRUE(content::ExecJs(contents(),
                              "document.getElementById('page-stop').click()"));
  EXPECT_EQ(Title(), "page-stop");

  // The console re-enables the button (as after its own "type terminate"
  // check): a click is still stopped, and the button is disabled again.
  ASSERT_TRUE(content::ExecJs(contents(),
                              "const b = document.getElementById('confirm');"
                              "b.disabled = false; b.click();"));
  EXPECT_EQ(Title(), "page-stop");
  EXPECT_TRUE(PollJs("document.getElementById('confirm').disabled"));

  TypePhrase("acme");
  EXPECT_EQ(content::EvalJs(contents(),
                            "document.getElementById('confirm').disabled"),
            true);
  TypePhrase("acme-prod");
  EXPECT_EQ(content::EvalJs(contents(),
                            "document.getElementById('confirm').disabled"),
            false);
  ASSERT_TRUE(content::ExecJs(contents(),
                              "document.getElementById('confirm').click()"));
  EXPECT_EQ(Title(), "confirmed");
}

// The account alias, when known, is the phrase and is named in the banner.
IN_PROC_BROWSER_TEST_F(ConsoleGuardrailsBrowserTest, AliasIsThePhrase) {
  TurnOn();
  ConsoleGuardContext context = ProdContext();
  context.account_alias = "acme-payments";
  EXPECT_EQ(context.ConfirmPhrase(), "acme-payments");
  SetConsoleGuardContext(contents(), context);
  LoadFixture("on");
  ASSERT_TRUE(content::ExecJs(contents(), "openDialog('Delete')"));
  ASSERT_TRUE(PollJs(base::StrCat({kBanner, " !== null"})));
  TypePhrase("acme-prod");
  EXPECT_EQ(content::EvalJs(contents(),
                            "document.getElementById('confirm').disabled"),
            true);
  TypePhrase("acme-payments");
  EXPECT_EQ(content::EvalJs(contents(),
                            "document.getElementById('confirm').disabled"),
            false);
}

// Turning the guard off and on again (its storage is emptied on unload)
// still guards tabs that already had a context.
IN_PROC_BROWSER_TEST_F(ConsoleGuardrailsBrowserTest, ContextSurvivesReload) {
  TurnOn();
  SetConsoleGuardContext(contents(), ProdContext());
  prefs()->SetBoolean(aws::kConsoleGuardrailsPref, false);
  ASSERT_TRUE(base::test::RunUntil([&] { return !GuardLoaded(); }));
  prefs()->SetBoolean(aws::kConsoleGuardrailsPref, true);
  ASSERT_TRUE(base::test::RunUntil([&] { return GuardLoaded(); }));
  LoadFixture("on");
}

// Dev, unknown and context-less tabs are not guarded.
IN_PROC_BROWSER_TEST_F(ConsoleGuardrailsBrowserTest, NotProdNotGuarded) {
  TurnOn();
  LoadFixture("off");  // No context.

  ConsoleGuardContext dev = ProdContext();
  dev.env = "dev";
  SetConsoleGuardContext(contents(), dev);
  LoadFixture("off");
  ASSERT_TRUE(content::ExecJs(contents(), "openDialog('Terminate')"));
  Sleep(base::Milliseconds(300));
  EXPECT_EQ(content::EvalJs(contents(), base::StrCat({kBanner, " === null"})),
            true);
  ASSERT_TRUE(content::ExecJs(contents(),
                              "document.getElementById('confirm').click()"));
  EXPECT_EQ(Title(), "confirmed");

  // Clearing the context of a prod tab turns the guard off for new pages.
  SetConsoleGuardContext(contents(), ProdContext());
  LoadFixture("on");
  SetConsoleGuardContext(contents(), std::nullopt);
  EXPECT_EQ(GetConsoleGuardContext(contents()), nullptr);
  LoadFixture("off");
}

// AC2: a destructive dialog the guard cannot make sense of (the confirm
// button reads "OK") keeps working, and a local diagnostic is recorded.
IN_PROC_BROWSER_TEST_F(ConsoleGuardrailsBrowserTest, FailsOpenWithDiagnostic) {
  TurnOn();
  SetConsoleGuardContext(contents(), ProdContext());
  LoadFixture("on");
  EXPECT_TRUE(GetConsoleGuardDiagnostics(browser()->GetProfile()).empty());
  ASSERT_TRUE(content::ExecJs(contents(), "openOdd()"));
  bool recorded = false;
  for (int i = 0; i < 50 && !recorded; ++i) {
    recorded = !GetConsoleGuardDiagnostics(browser()->GetProfile()).empty();
    if (!recorded) {
      Sleep(base::Milliseconds(100));
    }
  }
  ASSERT_TRUE(recorded);
  const std::string diagnostic =
      GetConsoleGuardDiagnostics(browser()->GetProfile()).back();
  EXPECT_NE(diagnostic.find("Delete bucket"), std::string::npos)
      << diagnostic;
  EXPECT_NE(diagnostic.find("/ec2/fixture"), std::string::npos) << diagnostic;
  ASSERT_TRUE(content::ExecJs(contents(),
                              "document.getElementById('odd-ok').click()"));
  EXPECT_EQ(Title(), "odd-confirmed");
}

}  // namespace
}  // namespace bhahma::guardrails
