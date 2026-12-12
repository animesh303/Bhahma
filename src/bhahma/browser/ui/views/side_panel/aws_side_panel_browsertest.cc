// Copyright 2026 The Bhahma Authors.
//
// The AWS side panel (specs/07-aws-side-panel, GUARD-R4) with the fake
// aws.exe (//bhahma/browser/aws:fake_aws) and a temp AWS_CONFIG_FILE. Nothing
// touches ~/.aws, a real CLI or AWS.
//
//   AwsSidePanelBrowserTest   PANEL-T1, PANEL-T2: entry only in AWS mode,
//                             nothing created before opening, closing kills
//   AwsPanelCliBrowserTest    PANEL-T3, PANEL-T4: run, stream, cancel, cap,
//                             env, history redaction
//   AwsPanelProdConfirmBrowserTest  GUARD-T4
//   AwsPanelLogsBrowserTest   PANEL-T5
//   AwsPanelCostBrowserTest   PANEL-T6
//   AwsPanelNoCliBrowserTest  PANEL-T7

#include <memory>
#include <string>
#include <vector>

#include "base/base_paths.h"
#include "base/environment.h"
#include "base/files/file_util.h"
#include "base/files/scoped_temp_dir.h"
#include "base/path_service.h"
#include "base/process/process.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_split.h"
#include "base/test/run_until.h"
#include "base/test/test_future.h"
#include "base/threading/thread_restrictions.h"
#include "bhahma/browser/aws/aws_cli_runner.h"
#include "bhahma/browser/aws/aws_mode.h"
#include "bhahma/browser/aws/aws_profile_service.h"
#include "bhahma/browser/aws/aws_profile_service_factory.h"
#include "bhahma/browser/containers/container_service.h"
#include "bhahma/browser/ui/views/side_panel/aws_side_panel.h"
#include "bhahma/browser/ui/webui/aws_panel/aws_panel_handler.h"
#include "bhahma/browser/ui/webui/aws_panel/aws_panel_ui.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/side_panel/side_panel_entry.h"
#include "chrome/browser/ui/side_panel/side_panel_registry.h"
#include "chrome/browser/ui/side_panel/side_panel_ui.h"
#include "chrome/test/base/in_process_browser_test.h"
#include "chrome/test/base/ui_test_utils.h"
#include "components/prefs/pref_service.h"
#include "content/public/browser/web_contents.h"
#include "content/public/browser/web_ui.h"
#include "content/public/test/browser_test.h"
#include "content/public/test/browser_test_utils.h"
#include "net/test/embedded_test_server/embedded_test_server.h"
#include "testing/gtest/include/gtest/gtest.h"

namespace bhahma::aws_panel {
namespace {

constexpr char kConfig[] =
    "[profile dev-acct]\n"
    "role_arn = arn:aws:iam::111111111111:role/Dev\n"
    "credential_source = Environment\n"
    "region = eu-west-1\n"
    "bhahma_env = dev\n"
    "\n"
    "[profile prod-acct]\n"
    "role_arn = arn:aws:iam::222222222222:role/Admin\n"
    "credential_source = Environment\n"
    "region = us-east-1\n"
    "bhahma_env = prod\n";

SidePanelEntry::Key Key() {
  return SidePanelEntry::Key(SidePanelEntry::Id::kBhahmaAws);
}

// Panel body data-* values written by aws_panel.ts.
constexpr char kCliAvailable[] = "1";  // CliState::kAvailable
constexpr char kCliNotFound[] = "2";   // CliState::kNotFound

class AwsSidePanelBrowserTest : public InProcessBrowserTest {
 protected:
  // False for the no-CLI test: PATH has no aws.exe.
  virtual bool WithFakeCli() const { return true; }
  virtual bool AwsModeAtStart() const { return true; }

  void SetUp() override {
    {
      base::ScopedAllowBlockingForTesting allow;
      ASSERT_TRUE(dir_.CreateUniqueTempDir());
      const base::FilePath config = dir_.GetPath().AppendASCII("config");
      ASSERT_TRUE(base::WriteFile(config, kConfig));
      pid_file_ = dir_.GetPath().AppendASCII("runs.txt");
      auto env = base::Environment::Create();
      env->SetVar("AWS_CONFIG_FILE", config.AsUTF8Unsafe());
      env->SetVar("FAKE_AWS_PID_FILE", pid_file_.AsUTF8Unsafe());
      env->SetVar("FAKE_AWS_TAIL_MS", "50");
      ASSERT_TRUE(base::PathService::Get(base::DIR_EXE, &exe_dir_));
      old_path_ = env->GetVar("PATH").value_or("");
      // out/<cfg> holds the component build's DLLs; out/<cfg>/fake_aws the
      // fake aws.exe. The real PATH is left out, so no real CLI is found.
      std::string path = exe_dir_.AsUTF8Unsafe();
      if (WithFakeCli()) {
        path = exe_dir_.AppendASCII("fake_aws").AsUTF8Unsafe() + ";" + path;
      }
      env->SetVar("PATH", path + ";C:\\Windows\\System32");
      aws::AwsCliRunner::SetPathOnlyForTesting(true);
    }
    InProcessBrowserTest::SetUp();
  }

  void TearDown() override {
    InProcessBrowserTest::TearDown();
    auto env = base::Environment::Create();
    env->UnSetVar("AWS_CONFIG_FILE");
    env->UnSetVar("FAKE_AWS_PID_FILE");
    env->UnSetVar("FAKE_AWS_TAIL_MS");
    env->UnSetVar("FAKE_AWS_CE");
    env->SetVar("PATH", old_path_);
    aws::AwsCliRunner::SetPathOnlyForTesting(false);
  }

  void SetUpOnMainThread() override {
    InProcessBrowserTest::SetUpOnMainThread();
    ASSERT_TRUE(embedded_test_server()->Start());
    SidePanelUI::From(browser())->DisableAnimationsForTesting();
    SetAwsMode(AwsModeAtStart());
  }

  void SetAwsMode(bool on) {
    browser()->GetProfile()->GetPrefs()->SetBoolean(aws::kAwsModeEnabledPref,
                                                    on);
  }

  void WaitForProfiles() {
    aws::AwsProfileService* profiles =
        aws::AwsProfileServiceFactory::GetForProfile(browser()->GetProfile());
    ASSERT_TRUE(profiles);
    // The first GetProfiles() starts the load.
    ASSERT_TRUE(base::test::RunUntil([&] {
      return profiles->GetProfiles().size() == 2 && profiles->loaded();
    }));
  }

  // The open panel's page. Not SidePanelUI::GetWebContentsForTest(): that
  // builds (and caches) another view.
  content::WebContents* panel() {
    AwsPanelUI* ui = AwsPanelUI::GetLatestForTesting();
    return ui ? ui->web_ui()->GetWebContents() : nullptr;
  }

  // Opens the panel and waits for the page to finish its first GetState.
  void OpenPanel() {
    WaitForProfiles();
    ASSERT_TRUE(ToggleAwsSidePanel(browser()));
    ASSERT_TRUE(base::test::RunUntil([&] {
      content::WebContents* contents = panel();
      return contents && !contents->IsLoading() &&
             content::EvalJs(contents, "document.body.dataset.ready === 'true'")
                 .ExtractBool();
    }));
  }

  void ClosePanel() {
    SidePanelUI::From(browser())->Close(
        SidePanelEntryHideReason::kSidePanelClosed,
        /*suppress_animations=*/true);
  }

  AwsPanelHandler* handler() {
    content::WebContents* contents = panel();
    return contents ? contents->GetWebUI()
                          ->GetController()
                          ->GetAs<AwsPanelUI>()
                          ->handler_for_testing()
                    : nullptr;
  }

  std::string Js(const std::string& script) {
    return content::EvalJs(panel(), script).ExtractString();
  }
  void Exec(const std::string& script) {
    ASSERT_TRUE(content::ExecJs(panel(), script));
  }
  bool WaitForJs(const std::string& condition) {
    return base::test::RunUntil([&] {
      return content::EvalJs(panel(), "!!(" + condition + ")").ExtractBool();
    });
  }

  // "<pid> <args...>" lines the fake CLI wrote.
  std::vector<std::string> Runs() {
    base::ScopedAllowBlockingForTesting allow;
    std::string text;
    base::ReadFileToString(pid_file_, &text);
    return base::SplitString(text, "\r\n", base::TRIM_WHITESPACE,
                             base::SPLIT_WANT_NONEMPTY);
  }
  int CountRuns(const std::string& needle) {
    int count = 0;
    for (const std::string& line : Runs()) {
      if (line.find(needle) != std::string::npos) {
        ++count;
      }
    }
    return count;
  }
  base::ProcessId PidOf(const std::string& needle) {
    for (const std::string& line : Runs()) {
      if (line.find(needle) != std::string::npos) {
        unsigned pid = 0;
        base::StringToUint(line.substr(0, line.find(' ')), &pid);
        return static_cast<base::ProcessId>(pid);
      }
    }
    return 0;
  }

  void SelectProfile(const std::string& profile) {
    Exec("document.getElementById('profile').value = '" + profile + "';"
         "document.getElementById('profile').dispatchEvent("
         "    new Event('change'));");
  }
  void TypeAndRun(const std::string& command) {
    Exec("document.getElementById('cli-input').value = " +
         content::JsReplace("$1", command) +
         ";document.getElementById('cli-form').requestSubmit();");
  }
  // Without the \r the fake CLI's text-mode stdout adds.
  std::string CliOutput() {
    return Js("document.getElementById('cli-output').textContent"
              ".replace(/\\r/g, '')");
  }

  base::ScopedTempDir dir_;
  base::FilePath pid_file_;
  base::FilePath exe_dir_;
  std::string old_path_;
};

// PANEL-T1 ------------------------------------------------------------------

class AwsSidePanelOffBrowserTest : public AwsSidePanelBrowserTest {
 protected:
  bool AwsModeAtStart() const override { return false; }
};

IN_PROC_BROWSER_TEST_F(AwsSidePanelOffBrowserTest, EntryOnlyInAwsMode) {
  SidePanelRegistry* registry = SidePanelRegistry::From(browser());
  const int launches = aws::AwsCliRunner::launch_count_for_testing();
  EXPECT_FALSE(IsAwsSidePanelAvailable(browser()));
  EXPECT_FALSE(registry->GetEntryForKey(Key()));
  EXPECT_FALSE(ToggleAwsSidePanel(browser()));

  SetAwsMode(true);
  EXPECT_TRUE(IsAwsSidePanelAvailable(browser()));
  EXPECT_TRUE(registry->GetEntryForKey(Key()));
  // PANEL-R1 AC1: registering the entry creates no renderer and no process.
  EXPECT_FALSE(panel());
  EXPECT_EQ(AwsPanelUI::instance_count_for_testing(), 0);
  EXPECT_EQ(aws::AwsCliRunner::launch_count_for_testing(), launches);

  OpenPanel();
  EXPECT_EQ(AwsPanelUI::instance_count_for_testing(), 1);

  // Turning AWS mode off closes the panel and removes the entry.
  SetAwsMode(false);
  EXPECT_FALSE(IsAwsSidePanelAvailable(browser()));
  EXPECT_FALSE(registry->GetEntryForKey(Key()));
  EXPECT_FALSE(
      SidePanelUI::From(browser())->IsSidePanelEntryShowing(Key()));
}

// PANEL-T2 ------------------------------------------------------------------

IN_PROC_BROWSER_TEST_F(AwsSidePanelBrowserTest, OpenAndCloseKillsProcesses) {
  OpenPanel();
  EXPECT_EQ(Js("document.body.dataset.cli"), kCliAvailable);
  ASSERT_TRUE(handler());

  // A tail and a long CLI command, both running.
  Exec("document.getElementById('log-group').value = '/ecs/web';"
       "document.getElementById('log-start').click();");
  TypeAndRun("aws sleep 60");
  ASSERT_TRUE(WaitForJs("document.body.dataset.tailRunning === 'true' && "
                        "document.body.dataset.cliRunning === 'true'"));
  ASSERT_TRUE(base::test::RunUntil(
      [&] { return PidOf("logs tail") && PidOf("sleep 60"); }));
  base::Process tail = base::Process::Open(PidOf("logs tail"));
  base::Process sleep = base::Process::Open(PidOf("sleep 60"));
  ASSERT_TRUE(tail.IsValid());
  ASSERT_TRUE(sleep.IsValid());
  EXPECT_EQ(handler()->run_count_for_testing(), 2u);

  ClosePanel();
  EXPECT_FALSE(SidePanelUI::From(browser())->IsSidePanelShowing());
  ASSERT_TRUE(base::test::RunUntil(
      [] { return AwsPanelUI::instance_count_for_testing() == 0; }))
      << "live panels: " << AwsPanelUI::instance_count_for_testing();
  // PANEL-R1 AC2: every process ends within 2 s.
  int code = 0;
  EXPECT_TRUE(tail.WaitForExitWithTimeout(base::Seconds(2), &code));
  EXPECT_TRUE(sleep.WaitForExitWithTimeout(base::Seconds(2), &code));

  // Opening again works and shows the same state.
  OpenPanel();
  EXPECT_EQ(Js("document.body.dataset.cli"), kCliAvailable);
}

// PANEL-T3, PANEL-T4 --------------------------------------------------------

using AwsPanelCliBrowserTest = AwsSidePanelBrowserTest;

IN_PROC_BROWSER_TEST_F(AwsPanelCliBrowserTest, RunsAndStreams) {
  OpenPanel();
  TypeAndRun("aws echo hello \"two words\"");
  ASSERT_TRUE(WaitForJs("document.getElementById('cli-output').textContent"
                        ".includes('Exited with code 0')"));
  const std::string output = CliOutput();
  EXPECT_NE(output.find("hello\n"), std::string::npos) << output;
  EXPECT_NE(output.find("two words\n"), std::string::npos) << output;

  // stderr is shown, styled apart.
  TypeAndRun("aws fail 3 broken");
  ASSERT_TRUE(WaitForJs("document.getElementById('cli-output').textContent"
                        ".includes('Exited with code 3')"));
  EXPECT_EQ(Js("document.querySelector('#cli-output .stderr').textContent"
               ".trim()"),
            "broken");
}

IN_PROC_BROWSER_TEST_F(AwsPanelCliBrowserTest, RejectsOtherPrograms) {
  OpenPanel();
  const int runs = static_cast<int>(Runs().size());
  TypeAndRun("cmd /c dir");
  ASSERT_TRUE(WaitForJs("!document.getElementById('cli-error').hidden"));
  TypeAndRun("aws s3 ls --profile prod-acct");
  ASSERT_TRUE(WaitForJs("document.getElementById('cli-error').textContent"
                        ".includes('--profile')"));
  TypeAndRun("aws echo \"unterminated");
  ASSERT_TRUE(WaitForJs("!document.getElementById('cli-error').hidden"));
  EXPECT_EQ(static_cast<int>(Runs().size()), runs);
}

IN_PROC_BROWSER_TEST_F(AwsPanelCliBrowserTest, CancelKillsWithinOneSecond) {
  OpenPanel();
  TypeAndRun("aws sleep 60");
  ASSERT_TRUE(WaitForJs("document.body.dataset.cliRunning === 'true'"));
  ASSERT_TRUE(base::test::RunUntil([&] { return PidOf("sleep 60") != 0; }));
  base::Process process = base::Process::Open(PidOf("sleep 60"));
  ASSERT_TRUE(process.IsValid());
  Exec("document.getElementById('cli-cancel').click();");
  int code = 0;
  // PANEL-R2 AC3.
  EXPECT_TRUE(process.WaitForExitWithTimeout(base::Seconds(1), &code));
  ASSERT_TRUE(WaitForJs("document.getElementById('cli-output').textContent"
                        ".includes('Cancelled')"));
  EXPECT_EQ(Js("document.body.dataset.cliRunning"), "false");
}

IN_PROC_BROWSER_TEST_F(AwsPanelCliBrowserTest, CapsOutputAtFiveMegabytes) {
  OpenPanel();
  TypeAndRun("aws flood 6000000");
  // Counters, not textContent: reading 5 MB on every poll is too slow.
  ASSERT_TRUE(WaitForJs("document.body.dataset.cliTruncated === 'true'"));
  const int length =
      content::EvalJs(panel(),
                      "Number(document.getElementById('cli-output')"
                      ".dataset.chars)")
          .ExtractInt();
  EXPECT_LE(length, 5 * 1024 * 1024);
  EXPECT_GT(length, 4 * 1024 * 1024);
}

IN_PROC_BROWSER_TEST_F(AwsPanelCliBrowserTest, PassesProfileAndRegion) {
  OpenPanel();
  SelectProfile("dev-acct");
  Exec("document.getElementById('region').value = 'eu-west-2';");
  TypeAndRun("aws env AWS_PROFILE AWS_REGION AWS_PAGER");
  ASSERT_TRUE(WaitForJs("document.getElementById('cli-output').textContent"
                        ".includes('Exited with code 0')"));
  const std::string output = CliOutput();
  EXPECT_NE(output.find("AWS_PROFILE=dev-acct"), std::string::npos) << output;
  EXPECT_NE(output.find("AWS_REGION=eu-west-2"), std::string::npos) << output;
  EXPECT_NE(output.find("AWS_PAGER=\n"), std::string::npos) << output;
}

IN_PROC_BROWSER_TEST_F(AwsPanelCliBrowserTest, HistoryIsRedacted) {
  OpenPanel();
  TypeAndRun(
      "aws echo --secret-access-key wJalrXUtnFEMI AKIAABCDEFGHIJKLMNOP");
  ASSERT_TRUE(WaitForJs("document.getElementById('cli-output').textContent"
                        ".includes('Exited with code 0')"));
  const base::DictValue& all = browser()->GetProfile()->GetPrefs()->GetDict(
      aws::kPanelCliHistoryPref);
  const base::ListValue* history = all.FindList(kNoContainerKey);
  ASSERT_TRUE(history);
  ASSERT_EQ(history->size(), 1u);
  const std::string entry = (*history)[0].GetString();
  EXPECT_EQ(entry.find("wJalrXUtnFEMI"), std::string::npos) << entry;
  EXPECT_EQ(entry.find("AKIAABCDEFGHIJKLMNOP"), std::string::npos) << entry;
  EXPECT_NE(entry.find("<redacted>"), std::string::npos) << entry;
  // The page's history list shows the same entry.
  EXPECT_EQ(Js("document.querySelector('#cli-history option').value"), entry);
}

// GUARD-T4 ------------------------------------------------------------------

using AwsPanelProdConfirmBrowserTest = AwsSidePanelBrowserTest;

IN_PROC_BROWSER_TEST_F(AwsPanelProdConfirmBrowserTest, ProdNeedsConfirmation) {
  OpenPanel();
  SelectProfile("prod-acct");
  TypeAndRun("aws ec2 terminate-instances --instance-ids i-0abc");
  ASSERT_TRUE(WaitForJs("document.body.dataset.confirming === 'true'"));
  EXPECT_EQ(CountRuns("terminate-instances"), 0);
  EXPECT_NE(Js("document.getElementById('confirm-target').textContent")
                .find("222222222222"),
            std::string::npos);
  EXPECT_TRUE(content::EvalJs(panel(),
                              "document.getElementById('confirm-run').disabled")
                  .ExtractBool());
  // The account ID must be typed.
  Exec("const f = document.getElementById('confirm-input');"
       "f.value = '222222222222'; f.dispatchEvent(new Event('input'));"
       "document.getElementById('confirm-run').click();");
  ASSERT_TRUE(WaitForJs("document.getElementById('cli-output').textContent"
                        ".includes('Exited with code')"));
  EXPECT_EQ(CountRuns("terminate-instances"), 1);

  // Read-only commands run straight away in prod.
  TypeAndRun("aws ec2 describe-instances");
  ASSERT_TRUE(base::test::RunUntil(
      [&] { return CountRuns("describe-instances") == 1; }));
  EXPECT_EQ(Js("document.body.dataset.confirming"), "false");
}

IN_PROC_BROWSER_TEST_F(AwsPanelProdConfirmBrowserTest, DevRunsWithoutAsking) {
  OpenPanel();
  SelectProfile("dev-acct");
  TypeAndRun("aws ec2 terminate-instances --instance-ids i-0abc");
  ASSERT_TRUE(base::test::RunUntil(
      [&] { return CountRuns("terminate-instances") == 1; }));
  EXPECT_NE(Js("document.body.dataset.confirming || ''"), "true");
}

// PANEL-T5 ------------------------------------------------------------------

using AwsPanelLogsBrowserTest = AwsSidePanelBrowserTest;

IN_PROC_BROWSER_TEST_F(AwsPanelLogsBrowserTest, ListsGroupsAndTails) {
  OpenPanel();
  // Typing in the field (here: an empty value) asks for the groups.
  Exec("document.getElementById('tab-logs').click();"
       "document.getElementById('log-group').dispatchEvent("
       "    new Event('input'));");
  ASSERT_TRUE(
      WaitForJs("document.getElementById('log-groups').dataset.count === '3'"))
      << Js("document.getElementById('log-error').textContent");
  EXPECT_EQ(Js("document.querySelector('#log-groups option').value"),
            "/aws/lambda/orders");

  // A prefix narrows the list.
  Exec("const g = document.getElementById('log-group');"
       "g.value = '/ecs'; g.dispatchEvent(new Event('input'));");
  ASSERT_TRUE(
      WaitForJs("document.getElementById('log-groups').dataset.count === '1'"));

  Exec("document.getElementById('log-group').value = '/ecs/web';"
       "document.getElementById('log-filter').value = 'ERROR';"
       "document.getElementById('log-start').click();");
  // PANEL-R3 AC1: lines arrive (the fake prints one every 50 ms).
  ASSERT_TRUE(WaitForJs(
      "Number(document.getElementById('log-output').dataset.lines) >= 3"));
  EXPECT_NE(Js("document.getElementById('log-output').textContent")
                .find("/ecs/web line"),
            std::string::npos);
  EXPECT_EQ(CountRuns("--filter-pattern=ERROR"), 1);
  EXPECT_EQ(CountRuns("--since=10m"), 1);

  // PANEL-R3 AC2: pause stops rendering, resume catches up, clear empties.
  Exec("document.getElementById('log-pause').click();");
  const int paused_at =
      content::EvalJs(panel(),
                      "Number(document.getElementById('log-output')"
                      ".dataset.lines)")
          .ExtractInt();
  base::PlatformThread::Sleep(base::Milliseconds(300));
  EXPECT_EQ(content::EvalJs(panel(),
                            "Number(document.getElementById('log-output')"
                            ".dataset.lines)")
                .ExtractInt(),
            paused_at);
  Exec("document.getElementById('log-pause').click();");
  ASSERT_TRUE(WaitForJs(
      "Number(document.getElementById('log-output').dataset.lines) > " +
      base::NumberToString(paused_at)));
  Exec("document.getElementById('log-clear').click();");
  EXPECT_EQ(content::EvalJs(panel(),
                            "Number(document.getElementById('log-output')"
                            ".dataset.lines)")
                .ExtractInt(),
            0);

  Exec("document.getElementById('log-stop').click();");
  ASSERT_TRUE(WaitForJs("document.body.dataset.tailRunning === 'false'"));
}

IN_PROC_BROWSER_TEST_F(AwsPanelLogsBrowserTest, ProfileSwitchStopsTail) {
  OpenPanel();
  Exec("document.getElementById('log-group').value = '/ecs/web';"
       "document.getElementById('log-start').click();");
  ASSERT_TRUE(WaitForJs("document.body.dataset.tailRunning === 'true'"));
  ASSERT_TRUE(base::test::RunUntil([&] { return PidOf("logs tail") != 0; }));
  base::Process tail = base::Process::Open(PidOf("logs tail"));

  // PANEL-R3 AC3: a container tab for another profile becomes active.
  containers::ContainerService* service =
      containers::ContainerServiceFactory::GetForProfile(
          browser()->GetProfile());
  const containers::Container container = service->EnsureForProfile("dev-acct");
  ASSERT_TRUE(service->OpenTab(browser(), container.id,
                               embedded_test_server()->GetURL("/title1.html")));
  ASSERT_TRUE(WaitForJs("document.body.dataset.tailRunning === 'false'"));
  int code = 0;
  EXPECT_TRUE(tail.WaitForExitWithTimeout(base::Seconds(2), &code));
  // The selectors follow the new tab's container (PANEL-R1).
  EXPECT_EQ(Js("document.getElementById('profile').value"), "dev-acct");
  EXPECT_EQ(Js("document.getElementById('region').value"), "eu-west-1");
}

// PANEL-T6 ------------------------------------------------------------------

using AwsPanelCostBrowserTest = AwsSidePanelBrowserTest;

IN_PROC_BROWSER_TEST_F(AwsPanelCostBrowserTest, ShowsCostAndCaches) {
  OpenPanel();
  SelectProfile("prod-acct");
  Exec("document.getElementById('tab-cost').click();");
  ASSERT_TRUE(WaitForJs("document.body.dataset.costStatus === '0'"));
  EXPECT_EQ(Js("document.body.dataset.costCached"), "false");
  EXPECT_EQ(content::EvalJs(panel(),
                            "document.querySelectorAll('#cost-services li')"
                            ".length")
                .ExtractInt(),
            5);
  EXPECT_NE(Js("document.querySelector('#cost-services li').textContent")
                .find("Amazon Elastic Compute Cloud - Compute"),
            std::string::npos);
  EXPECT_EQ(CountRuns("get-cost-and-usage"), 1);

  // The handler's numbers: 209 to date, plus a 191 forecast.
  base::test::TestFuture<mojom::CostReportPtr> cached;
  handler()->GetCost("prod-acct", /*force_refresh=*/false,
                     cached.GetCallback());
  const mojom::CostReportPtr& report = cached.Get();
  EXPECT_TRUE(report->from_cache);
  EXPECT_DOUBLE_EQ(report->month_to_date, 209.0);
  EXPECT_DOUBLE_EQ(report->forecast_month_end, 400.0);
  EXPECT_EQ(report->currency, "USD");
  // PANEL-R4 AC1: cached, so no second Cost Explorer call.
  EXPECT_EQ(CountRuns("get-cost-and-usage"), 1);

  // Refresh queries again.
  Exec("document.getElementById('cost-refresh').click();");
  ASSERT_TRUE(base::test::RunUntil(
      [&] { return CountRuns("get-cost-and-usage") == 2; }));
}

IN_PROC_BROWSER_TEST_F(AwsPanelCostBrowserTest, AccessDeniedIsExplained) {
  base::Environment::Create()->SetVar("FAKE_AWS_CE", "denied");
  OpenPanel();
  SelectProfile("dev-acct");
  Exec("document.getElementById('tab-cost').click();");
  // CostStatus::kAccessDenied.
  ASSERT_TRUE(WaitForJs("document.body.dataset.costStatus === '1'"));
  EXPECT_EQ(Js("document.getElementById('cost-error').textContent"),
            "This role lacks ce:GetCostAndUsage");
}

IN_PROC_BROWSER_TEST_F(AwsPanelCostBrowserTest, ParsesCostExplorerJson) {
  std::optional<CostFigures> figures = ParseCostAndUsage(R"({
      "ResultsByTime": [{"Groups": [
        {"Keys": ["A"], "Metrics": {"UnblendedCost": {"Amount": "1.5", "Unit": "EUR"}}},
        {"Keys": ["B"], "Metrics": {"UnblendedCost": {"Amount": "3", "Unit": "EUR"}}},
        {"Keys": ["C"], "Metrics": {"UnblendedCost": {"Amount": "bad"}}}
      ]}]})");
  ASSERT_TRUE(figures);
  EXPECT_EQ(figures->currency, "EUR");
  EXPECT_DOUBLE_EQ(figures->month_to_date, 4.5);
  ASSERT_EQ(figures->top_services.size(), 2u);
  EXPECT_EQ(figures->top_services[0].first, "B");
  EXPECT_FALSE(ParseCostAndUsage("not json"));
  EXPECT_EQ(ParseCostForecast(R"({"Total": {"Amount": "12.5"}})"), 12.5);
  EXPECT_EQ(ShortCliError("\n\nAn error occurred (X)\nmore"),
            "An error occurred (X)");
}

// PANEL-T7 ------------------------------------------------------------------

class AwsPanelNoCliBrowserTest : public AwsSidePanelBrowserTest {
 protected:
  bool WithFakeCli() const override { return false; }
};

IN_PROC_BROWSER_TEST_F(AwsPanelNoCliBrowserTest, ShowsInstallInstructions) {
  OpenPanel();
  // PANEL-R5 AC1.
  EXPECT_EQ(Js("document.body.dataset.cli"), kCliNotFound);
  EXPECT_FALSE(content::EvalJs(panel(),
                               "document.getElementById('no-cli').hidden")
                   .ExtractBool());
  for (const char* tab : {"panel-logs", "panel-cli", "panel-cost"}) {
    EXPECT_TRUE(content::EvalJs(panel(), std::string("document.getElementById('") +
                                             tab + "').hidden")
                    .ExtractBool())
        << tab;
  }
  // The handler refuses to run anything.
  base::test::TestFuture<mojom::RunResponsePtr> response;
  mojo::PendingRemote<mojom::RunObserver> observer;
  std::ignore = observer.InitWithNewPipeAndPassReceiver();
  handler()->RunCli("aws s3 ls", "", "", false, std::move(observer),
                    response.GetCallback());
  EXPECT_EQ(response.Get()->status, mojom::RunStatus::kNoCli);

  // Installing the CLI and checking again shows the tools.
  base::Environment::Create()->SetVar(
      "PATH", exe_dir_.AppendASCII("fake_aws").AsUTF8Unsafe() + ";" +
                  exe_dir_.AsUTF8Unsafe());
  Exec("document.getElementById('recheck').click();");
  ASSERT_TRUE(WaitForJs("document.body.dataset.cli === '1'"));
  EXPECT_FALSE(content::EvalJs(panel(),
                               "document.getElementById('panel-cli').hidden")
                   .ExtractBool());
}

}  // namespace
}  // namespace bhahma::aws_panel
