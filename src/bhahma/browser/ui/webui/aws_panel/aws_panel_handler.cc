// Copyright 2026 The Bhahma Authors.

#include "bhahma/browser/ui/webui/aws_panel/aws_panel_handler.h"

#include <algorithm>
#include <limits>
#include <utility>

#include "base/functional/bind.h"
#include "base/json/json_reader.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_split.h"
#include "base/strings/string_util.h"
#include "base/strings/stringprintf.h"
#include "base/task/thread_pool.h"
#include "base/values.h"
#include "bhahma/browser/aws/aws_mode.h"
#include "bhahma/browser/aws/aws_profile_service_factory.h"
#include "bhahma/browser/containers/container_identity.h"
#include "bhahma/browser/containers/container_session.h"
#include "bhahma/browser/guardrails/env_rules.h"
#include "bhahma/browser/ui/webui/aws_panel/aws_panel_run.h"
#include "bhahma/components/aws/aws_profile.h"
#include "bhahma/components/aws/cli_args.h"
#include "bhahma/components/aws/cli_history.h"
#include "bhahma/components/aws/cli_mutation.h"
#include "bhahma/components/aws/cli_version.h"
#include "bhahma/components/aws/env_classifier.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/webui/top_chrome/top_chrome_web_ui_controller.h"
#include "chrome/browser/ui/webui/webui_embedding_context.h"
#include "components/prefs/pref_service.h"
#include "components/prefs/scoped_user_pref_update.h"
#include "components/tabs/public/tab_interface.h"
#include "content/public/browser/web_contents.h"

namespace bhahma::aws_panel {
namespace {

constexpr base::TimeDelta kVersionTimeout = base::Seconds(15);
constexpr base::TimeDelta kCliTimeout = base::Minutes(15);
constexpr base::TimeDelta kTailTimeout = base::Hours(12);
constexpr base::TimeDelta kQueryTimeout = base::Seconds(60);
constexpr size_t kQueryOutputCap = 1024 * 1024;
constexpr size_t kMaxLogGroups = 50;
constexpr char kAccessDeniedMessage[] = "This role lacks ce:GetCostAndUsage";
// Cost Explorer's endpoint is in us-east-1 whatever the profile's region.
constexpr char kCostRegion[] = "us-east-1";

bool IsLogGroupChar(char c) {
  return base::IsAsciiAlphaNumeric(c) || c == '.' || c == '-' || c == '_' ||
         c == '/' || c == '#';
}

bool IsValidLogGroup(std::string_view name, bool allow_empty) {
  if (name.empty()) {
    return allow_empty;
  }
  return name.size() <= 512 && name[0] != '-' &&
         std::all_of(name.begin(), name.end(), IsLogGroupChar);
}

// "10m", "2h", "1d", "1w" (PANEL-R3).
bool IsValidSince(std::string_view since) {
  if (since.empty()) {
    return true;
  }
  if (since.size() < 2 || since.size() > 7) {
    return false;
  }
  const char unit = since.back();
  if (unit != 's' && unit != 'm' && unit != 'h' && unit != 'd' && unit != 'w') {
    return false;
  }
  return std::all_of(since.begin(), since.end() - 1, base::IsAsciiDigit<char>);
}

bool IsValidRegion(std::string_view region) {
  return region.size() <= 32 &&
         std::all_of(region.begin(), region.end(), [](char c) {
           return base::IsAsciiLower(c) || base::IsAsciiDigit(c) || c == '-';
         });
}

bool HasProfileOption(const std::vector<std::string>& args) {
  return std::any_of(args.begin(), args.end(), [](const std::string& arg) {
    return arg == "--profile" || arg.starts_with("--profile=");
  });
}

std::string DateString(const base::Time::Exploded& e) {
  return base::StringPrintf("%04d-%02d-%02d", e.year, e.month, e.day_of_month);
}

std::optional<double> AmountOf(const base::DictValue* metric) {
  if (!metric) {
    return std::nullopt;
  }
  const std::string* amount = metric->FindString("Amount");
  double value = 0;
  if (!amount || !base::StringToDouble(*amount, &value)) {
    return std::nullopt;
  }
  return value;
}

base::DictValue CostToDict(const mojom::CostReport& report) {
  base::DictValue dict;
  dict.Set("fetched", report.fetched_at);
  dict.Set("currency", report.currency);
  dict.Set("mtd", report.month_to_date);
  dict.Set("has_forecast", report.has_forecast);
  dict.Set("forecast", report.forecast_month_end);
  base::ListValue top;
  for (const auto& service : report.top_services) {
    base::DictValue item;
    item.Set("service", service->service);
    item.Set("amount", service->amount);
    top.Append(std::move(item));
  }
  dict.Set("top", std::move(top));
  return dict;
}

mojom::CostReportPtr CostFromDict(const base::DictValue& dict) {
  auto report = mojom::CostReport::New();
  report->status = mojom::CostStatus::kOk;
  report->fetched_at = dict.FindDouble("fetched").value_or(0);
  if (const std::string* currency = dict.FindString("currency")) {
    report->currency = *currency;
  }
  report->month_to_date = dict.FindDouble("mtd").value_or(0);
  report->has_forecast = dict.FindBool("has_forecast").value_or(false);
  report->forecast_month_end = dict.FindDouble("forecast").value_or(0);
  if (const base::ListValue* top = dict.FindList("top")) {
    for (const base::Value& item : *top) {
      if (!item.is_dict()) {
        continue;
      }
      const std::string* service = item.GetDict().FindString("service");
      report->top_services.push_back(mojom::ServiceCost::New(
          service ? *service : std::string(),
          item.GetDict().FindDouble("amount").value_or(0)));
    }
  }
  report->from_cache = true;
  return report;
}

}  // namespace

std::optional<CostFigures> ParseCostAndUsage(const std::string& json) {
  std::optional<base::DictValue> dict =
      base::JSONReader::ReadDict(json, base::JSON_PARSE_RFC);
  if (!dict) {
    return std::nullopt;
  }
  const base::ListValue* results = dict->FindList("ResultsByTime");
  if (!results) {
    return std::nullopt;
  }
  CostFigures figures;
  std::map<std::string, double> by_service;
  for (const base::Value& period : *results) {
    if (!period.is_dict()) {
      continue;
    }
    const base::ListValue* groups = period.GetDict().FindList("Groups");
    if (!groups) {
      continue;
    }
    for (const base::Value& group : *groups) {
      if (!group.is_dict()) {
        continue;
      }
      const base::ListValue* keys = group.GetDict().FindList("Keys");
      const base::DictValue* metric =
          group.GetDict().FindDictByDottedPath("Metrics.UnblendedCost");
      std::optional<double> amount = AmountOf(metric);
      if (!keys || keys->empty() || !(*keys)[0].is_string() || !amount) {
        continue;
      }
      if (figures.currency.empty()) {
        if (const std::string* unit = metric->FindString("Unit")) {
          figures.currency = *unit;
        }
      }
      by_service[(*keys)[0].GetString()] += *amount;
      figures.month_to_date += *amount;
    }
  }
  std::vector<std::pair<std::string, double>> services(by_service.begin(),
                                                       by_service.end());
  std::stable_sort(services.begin(), services.end(),
                   [](const auto& a, const auto& b) {
                     return a.second > b.second;
                   });
  if (services.size() > 5) {
    services.resize(5);
  }
  figures.top_services = std::move(services);
  return figures;
}

std::optional<double> ParseCostForecast(const std::string& json) {
  std::optional<base::DictValue> dict =
      base::JSONReader::ReadDict(json, base::JSON_PARSE_RFC);
  if (!dict) {
    return std::nullopt;
  }
  return AmountOf(dict->FindDict("Total"));
}

std::vector<std::string> ParseLogGroups(const std::string& json) {
  std::vector<std::string> names;
  std::optional<base::DictValue> dict =
      base::JSONReader::ReadDict(json, base::JSON_PARSE_RFC);
  if (!dict) {
    return names;
  }
  if (const base::ListValue* groups = dict->FindList("logGroups")) {
    for (const base::Value& group : *groups) {
      if (!group.is_dict()) {
        continue;
      }
      if (const std::string* name =
              group.GetDict().FindString("logGroupName")) {
        names.push_back(*name);
      }
    }
  }
  return names;
}

std::string ShortCliError(const std::string& stderr_text) {
  for (std::string_view line : base::SplitStringPiece(
           stderr_text, "\r\n", base::TRIM_WHITESPACE,
           base::SPLIT_WANT_NONEMPTY)) {
    std::string out(line.substr(0, 200));
    return out;
  }
  return "The AWS CLI failed.";
}

// Output of a command the handler reads itself (not streamed to the page).
struct AwsPanelHandler::Collected {
  std::unique_ptr<aws::AwsCliRunner::Job> job;
  std::string out;
  std::string err;
  CollectCallback callback;
};

AwsPanelHandler::AwsPanelHandler(
    TopChromeWebUIController* webui_controller,
    content::WebContents* panel_contents,
    mojo::PendingReceiver<mojom::PageHandler> receiver)
    : webui_controller_(webui_controller),
      panel_contents_(panel_contents),
      profile_(Profile::FromBrowserContext(panel_contents->GetBrowserContext())),
      receiver_(this, std::move(receiver)) {
  if (aws::AwsProfileService* profiles =
          aws::AwsProfileServiceFactory::GetForProfile(profile_)) {
    // Observing loads ~/.aws/config (or AWS_CONFIG_FILE).
    profiles_observation_.Observe(profiles);
  }
}

AwsPanelHandler::~AwsPanelHandler() {
  // Close the pipe first: pending replies (log groups, cost, state) are then
  // dropped legitimately.
  receiver_.reset();
  waiting_state_.clear();
  waiting_recheck_.clear();
  // Destroying the runs and collectors kills their processes (PANEL-R1 AC2).
  collected_.clear();
  runs_.clear();
}

void AwsPanelHandler::SetPage(mojo::PendingRemote<mojom::Page> page) {
  page_.reset();
  page_.Bind(std::move(page));
  WatchWindow();
}

void AwsPanelHandler::GetState(GetStateCallback callback) {
  WatchWindow();
  waiting_state_.push_back(std::move(callback));
  StartCliCheck();
  MaybeAnswerState();
}

void AwsPanelHandler::RecheckCli(RecheckCliCallback callback) {
  waiting_recheck_.push_back(std::move(callback));
  if (!cli_check_done_ && cli_check_started_) {
    return;  // A check is running; it answers.
  }
  cli_check_started_ = false;
  cli_check_done_ = false;
  cli_state_ = mojom::CliState::kChecking;
  StartCliCheck();
}

void AwsPanelHandler::ShowUI() {
  WatchWindow();
  // The side panel shows (and later destroys) the view only once the page
  // says it is ready.
  if (auto embedder = webui_controller_->embedder()) {
    embedder->ShowUI();
  }
}

void AwsPanelHandler::StartCliCheck() {
  if (cli_check_started_) {
    return;
  }
  cli_check_started_ = true;
  base::ThreadPool::PostTaskAndReplyWithResult(
      FROM_HERE, {base::MayBlock(), base::TaskPriority::USER_VISIBLE},
      base::BindOnce(&aws::AwsCliRunner::FindAwsExecutable),
      base::BindOnce(&AwsPanelHandler::OnCliFound,
                     weak_factory_.GetWeakPtr()));
}

void AwsPanelHandler::OnCliFound(std::optional<base::FilePath> exe) {
  if (!exe) {
    runner_.reset();
    OnCliVersion(base::FilePath(), aws::AwsCliRunner::Result(), std::string(),
                 std::string());
    return;
  }
  probe_runner_ = std::make_unique<aws::AwsCliRunner>(*exe);
  aws::AwsCliRunner::Options options;
  options.timeout = kVersionTimeout;
  options.max_output_bytes = 16 * 1024;
  options.environment[FILE_PATH_LITERAL("AWS_PAGER")] = FILE_PATH_LITERAL("");
  Collect(*probe_runner_, {"--version"}, std::move(options),
          base::BindOnce(&AwsPanelHandler::OnCliVersion,
                         weak_factory_.GetWeakPtr(), *exe));
}

void AwsPanelHandler::OnCliVersion(base::FilePath exe,
                                   aws::AwsCliRunner::Result result,
                                   std::string out,
                                   std::string err) {
  cli_check_done_ = true;
  cli_version_.clear();
  probe_runner_.reset();
  if (exe.empty() || !result.launched) {
    cli_state_ = mojom::CliState::kNotFound;
    runner_.reset();
  } else {
    // Older CLIs print the version on stderr.
    std::optional<aws::CliVersion> version = aws::ParseCliVersion(out);
    if (!version) {
      version = aws::ParseCliVersion(err);
    }
    if (version && aws::IsSupportedCliVersion(*version)) {
      cli_state_ = mojom::CliState::kAvailable;
      cli_version_ = version->text;
      runner_ = std::make_unique<aws::AwsCliRunner>(exe);
    } else {
      cli_state_ = mojom::CliState::kTooOld;
      cli_version_ = version ? version->text : std::string();
      runner_.reset();
    }
  }
  std::vector<RecheckCliCallback> rechecks = std::move(waiting_recheck_);
  for (RecheckCliCallback& callback : rechecks) {
    std::move(callback).Run(CliStatus());
  }
  MaybeAnswerState();
}

mojom::CliStatusPtr AwsPanelHandler::CliStatus() const {
  return mojom::CliStatus::New(cli_state_, cli_version_);
}

bool AwsPanelHandler::cli_ready() const {
  return cli_state_ == mojom::CliState::kAvailable && runner_;
}

void AwsPanelHandler::MaybeAnswerState() {
  if (!cli_check_done_ || waiting_state_.empty()) {
    return;
  }
  aws::AwsProfileService* profiles =
      aws::AwsProfileServiceFactory::GetForProfile(profile_);
  if (profiles && !profiles->loaded()) {
    return;  // OnAwsProfilesChanged() comes back here.
  }
  std::vector<GetStateCallback> waiting = std::move(waiting_state_);
  for (GetStateCallback& callback : waiting) {
    std::move(callback).Run(BuildState());
  }
}

void AwsPanelHandler::OnAwsProfilesChanged() {
  if (!waiting_state_.empty()) {
    MaybeAnswerState();
    return;
  }
  if (page_) {
    page_->OnProfilesChanged(BuildProfiles());
  }
}

std::vector<mojom::ProfilePtr> AwsPanelHandler::BuildProfiles() {
  std::vector<mojom::ProfilePtr> out;
  aws::AwsProfileService* profiles =
      aws::AwsProfileServiceFactory::GetForProfile(profile_);
  if (!profiles || !profiles->loaded()) {
    return out;
  }
  for (const aws::AwsProfile& profile : profiles->GetProfiles()) {
    out.push_back(mojom::Profile::New(
        profile.name, profile.region, profile.account_id,
        std::string(aws::EnvName(
            guardrails::ClassifyProfile(profile, *profile_->GetPrefs())))));
  }
  return out;
}

mojom::PanelStatePtr AwsPanelHandler::BuildState() {
  auto state = mojom::PanelState::New();
  state->cli = CliStatus();
  state->profiles = BuildProfiles();
  state->active = BuildActive();
  active_profile_ = state->active->profile;
  state->history = GetHistory(HistoryKey());
  return state;
}

BrowserWindowInterface* AwsPanelHandler::GetWindow() {
  return webui::GetBrowserWindowInterface(panel_contents_);
}

content::WebContents* AwsPanelHandler::GetActiveContents() {
  if (active_for_testing_) {
    return active_for_testing_;
  }
  BrowserWindowInterface* window = GetWindow();
  tabs::TabInterface* tab = window ? window->GetActiveTabInterface() : nullptr;
  return tab ? tab->GetContents() : nullptr;
}

void AwsPanelHandler::SetActiveContentsForTesting(
    content::WebContents* contents) {
  active_for_testing_ = contents;
  OnActiveTabChanged(nullptr);
}

void AwsPanelHandler::WatchWindow() {
  if (active_tab_subscription_) {
    return;
  }
  if (BrowserWindowInterface* window = GetWindow()) {
    active_tab_subscription_ = window->RegisterActiveTabDidChange(
        base::BindRepeating(&AwsPanelHandler::OnActiveTabChanged,
                            base::Unretained(this)));
  }
}

void AwsPanelHandler::OnActiveTabChanged(BrowserWindowInterface* window) {
  mojom::ActiveContainerPtr active = BuildActive();
  if (active->profile != active_profile_ && tail_run_) {
    // PANEL-R3 AC3: the tail belonged to the previous profile.
    if (auto it = runs_.find(tail_run_); it != runs_.end()) {
      it->second->Cancel();
    }
  }
  active_profile_ = active->profile;
  if (page_) {
    page_->OnActiveContainerChanged(std::move(active),
                                    GetHistory(HistoryKey()));
  }
}

mojom::ActiveContainerPtr AwsPanelHandler::BuildActive() {
  auto active = mojom::ActiveContainer::New();
  content::WebContents* contents = GetActiveContents();
  if (!contents) {
    return active;
  }
  active->container_id =
      containers::SessionContainerId(contents).value_or(std::string());
  if (std::optional<containers::ContainerIdentity> identity =
          containers::IdentityForContents(contents)) {
    active->profile = identity->profile;
    active->region = identity->region;
  }
  return active;
}

std::string AwsPanelHandler::HistoryKey() {
  content::WebContents* contents = GetActiveContents();
  std::optional<std::string> id =
      contents ? containers::SessionContainerId(contents) : std::nullopt;
  return id && !id->empty() ? *id : std::string(kNoContainerKey);
}

std::vector<std::string> AwsPanelHandler::GetHistory(const std::string& key) {
  std::vector<std::string> history;
  const base::DictValue& all =
      profile_->GetPrefs()->GetDict(aws::kPanelCliHistoryPref);
  if (const base::ListValue* list = all.FindList(key)) {
    for (const base::Value& item : *list) {
      if (item.is_string() && history.size() < aws::kMaxCliHistory) {
        history.push_back(item.GetString());
      }
    }
  }
  return history;
}

void AwsPanelHandler::SaveHistory(const std::string& key,
                                  const std::vector<std::string>& args) {
  std::vector<std::string> history = GetHistory(key);
  // Redacts before storing (PANEL-R2 AC4).
  aws::AddToCliHistory(history, args);
  base::ListValue list;
  for (std::string& entry : history) {
    list.Append(std::move(entry));
  }
  ScopedDictPrefUpdate update(profile_->GetPrefs(), aws::kPanelCliHistoryPref);
  update->Set(key, std::move(list));
}

bool AwsPanelHandler::IsValidTarget(const std::string& profile,
                                    const std::string& region) {
  if (!IsValidRegion(region)) {
    return false;
  }
  if (profile.empty()) {
    return true;
  }
  aws::AwsProfileService* profiles =
      aws::AwsProfileServiceFactory::GetForProfile(profile_);
  return profiles && profiles->loaded() && profiles->FindProfile(profile);
}

aws::AwsCliRunner::Options AwsPanelHandler::OptionsFor(
    const std::string& profile,
    const std::string& region) {
  aws::AwsCliRunner::Options options;
  // Names only; the CLI resolves credentials itself (C6).
  if (!profile.empty()) {
    options.environment[FILE_PATH_LITERAL("AWS_PROFILE")] =
        base::FilePath::FromUTF8Unsafe(profile).value();
  }
  if (!region.empty()) {
    options.environment[FILE_PATH_LITERAL("AWS_REGION")] =
        base::FilePath::FromUTF8Unsafe(region).value();
  }
  options.environment[FILE_PATH_LITERAL("AWS_PAGER")] = FILE_PATH_LITERAL("");
  return options;
}

uint32_t AwsPanelHandler::StartRun(
    std::vector<std::string> args,
    aws::AwsCliRunner::Options options,
    mojo::PendingRemote<mojom::RunObserver> observer) {
  const uint32_t run_id = next_run_id_++;
  auto run = std::make_unique<PanelRun>(
      run_id, std::move(observer),
      base::BindOnce(&AwsPanelHandler::OnRunFinished,
                     weak_factory_.GetWeakPtr()));
  PanelRun* raw = run.get();
  runs_[run_id] = std::move(run);
  raw->Start(*runner_, std::move(args), std::move(options));
  return run_id;
}

void AwsPanelHandler::OnRunFinished(uint32_t run_id) {
  runs_.erase(run_id);
  if (cli_run_ == run_id) {
    cli_run_ = 0;
  }
  if (tail_run_ == run_id) {
    tail_run_ = 0;
  }
}

void AwsPanelHandler::Collect(aws::AwsCliRunner& runner,
                              std::vector<std::string> args,
                              aws::AwsCliRunner::Options options,
                              CollectCallback callback) {
  const uint32_t id = next_run_id_++;
  auto collected = std::make_unique<Collected>();
  collected->callback = std::move(callback);
  Collected* raw = collected.get();
  collected_[id] = std::move(collected);
  raw->job = runner.Run(
      std::move(args), std::move(options),
      base::BindRepeating(
          [](Collected* collected, aws::AwsCliRunner::Stream stream,
             std::string chunk) {
            (stream == aws::AwsCliRunner::Stream::kStdout ? collected->out
                                                         : collected->err)
                .append(chunk);
          },
          base::Unretained(raw)),
      base::BindOnce(&AwsPanelHandler::OnCollected, weak_factory_.GetWeakPtr(),
                     id));
}

void AwsPanelHandler::OnCollected(uint32_t id,
                                  aws::AwsCliRunner::Result result) {
  auto it = collected_.find(id);
  if (it == collected_.end()) {
    return;
  }
  std::unique_ptr<Collected> collected = std::move(it->second);
  collected_.erase(it);
  std::move(collected->callback)
      .Run(result, std::move(collected->out), std::move(collected->err));
  // `collected` (and its finished job) goes away here.
}

void AwsPanelHandler::RunCli(const std::string& input,
                             const std::string& profile,
                             const std::string& region,
                             bool confirmed,
                             mojo::PendingRemote<mojom::RunObserver> observer,
                             RunCliCallback callback) {
  auto response = mojom::RunResponse::New();
  if (!cli_ready()) {
    response->status = mojom::RunStatus::kNoCli;
    std::move(callback).Run(std::move(response));
    return;
  }
  std::optional<std::vector<std::string>> args = aws::ParseAwsCommand(input);
  if (!args) {
    response->status = mojom::RunStatus::kRejected;
    response->message =
        "Type an aws command, like \"aws s3 ls\". Other programs, pipes and "
        "unterminated quotes are not accepted.";
    std::move(callback).Run(std::move(response));
    return;
  }
  if (HasProfileOption(*args)) {
    response->status = mojom::RunStatus::kRejected;
    response->message = "Choose the profile in the panel, not with --profile.";
    std::move(callback).Run(std::move(response));
    return;
  }
  if (!IsValidTarget(profile, region)) {
    response->status = mojom::RunStatus::kRejected;
    response->message = "Unknown profile or region.";
    std::move(callback).Run(std::move(response));
    return;
  }
  if (cli_run_) {
    response->status = mojom::RunStatus::kBusy;
    response->message = "A command is already running.";
    std::move(callback).Run(std::move(response));
    return;
  }
  // GUARD-R4: a mutating command for a prod profile needs confirmation.
  if (!confirmed && aws::IsMutating(*args)) {
    aws::AwsProfileService* profiles =
        aws::AwsProfileServiceFactory::GetForProfile(profile_);
    const aws::AwsProfile* target =
        profiles && profiles->loaded()
            ? profiles->FindProfile(profile.empty() ? "default" : profile)
            : nullptr;
    if (target && guardrails::ClassifyProfile(*target, *profile_->GetPrefs()) ==
                      aws::AwsEnv::kProd) {
      response->status = mojom::RunStatus::kNeedsConfirmation;
      response->command = aws::FormatCliCommand(aws::RedactForHistory(*args));
      response->profile = target->name;
      response->account_id = target->account_id;
      std::move(callback).Run(std::move(response));
      return;
    }
  }
  const std::string key = HistoryKey();
  SaveHistory(key, *args);
  aws::AwsCliRunner::Options options = OptionsFor(profile, region);
  options.timeout = kCliTimeout;
  options.max_output_bytes = kCliOutputCap;
  cli_run_ = StartRun(std::move(*args), std::move(options), std::move(observer));
  response->status = mojom::RunStatus::kStarted;
  response->run_id = cli_run_;
  response->history = GetHistory(key);
  std::move(callback).Run(std::move(response));
}

void AwsPanelHandler::Cancel(uint32_t run_id) {
  if (auto it = runs_.find(run_id); it != runs_.end()) {
    it->second->Cancel();
  }
}

void AwsPanelHandler::ListLogGroups(const std::string& profile,
                                    const std::string& region,
                                    const std::string& prefix,
                                    ListLogGroupsCallback callback) {
  auto response = mojom::LogGroupsResponse::New();
  if (!cli_ready()) {
    response->error = "The AWS CLI is not available.";
    std::move(callback).Run(std::move(response));
    return;
  }
  if (!IsValidTarget(profile, region) ||
      !IsValidLogGroup(prefix, /*allow_empty=*/true)) {
    response->error = "Invalid profile, region or prefix.";
    std::move(callback).Run(std::move(response));
    return;
  }
  std::vector<std::string> args = {"logs", "describe-log-groups"};
  if (!prefix.empty()) {
    args.push_back("--log-group-name-prefix=" + prefix);
  }
  args.insert(args.end(), {"--max-items", "50", "--output", "json"});
  aws::AwsCliRunner::Options options = OptionsFor(profile, region);
  options.timeout = kQueryTimeout;
  options.max_output_bytes = kQueryOutputCap;
  Collect(*runner_, std::move(args), std::move(options),
          base::BindOnce(&AwsPanelHandler::OnLogGroups,
                         weak_factory_.GetWeakPtr(), prefix,
                         std::move(callback)));
}

void AwsPanelHandler::OnLogGroups(std::string prefix,
                                  ListLogGroupsCallback callback,
                                  aws::AwsCliRunner::Result result,
                                  std::string out,
                                  std::string err) {
  auto response = mojom::LogGroupsResponse::New();
  if (!result.launched || result.exit_code != 0) {
    response->error = ShortCliError(err);
    std::move(callback).Run(std::move(response));
    return;
  }
  for (std::string& name : ParseLogGroups(out)) {
    if (name.starts_with(prefix) && response->groups.size() < kMaxLogGroups) {
      response->groups.push_back(std::move(name));
    }
  }
  std::move(callback).Run(std::move(response));
}

void AwsPanelHandler::StartTail(const std::string& profile,
                                const std::string& region,
                                const std::string& group,
                                const std::string& filter,
                                const std::string& since,
                                mojo::PendingRemote<mojom::RunObserver> observer,
                                StartTailCallback callback) {
  auto response = mojom::RunResponse::New();
  if (!cli_ready()) {
    response->status = mojom::RunStatus::kNoCli;
    std::move(callback).Run(std::move(response));
    return;
  }
  if (!IsValidTarget(profile, region) ||
      !IsValidLogGroup(group, /*allow_empty=*/false) || !IsValidSince(since) ||
      filter.size() > 1024) {
    response->status = mojom::RunStatus::kRejected;
    response->message = "Pick a log group; since is like 10m, 1h or 2d.";
    std::move(callback).Run(std::move(response));
    return;
  }
  // One tail at a time: the old one is killed.
  if (tail_run_) {
    runs_.erase(tail_run_);
    tail_run_ = 0;
  }
  std::vector<std::string> args = {"logs", "tail", group, "--follow",
                                   "--format", "short"};
  if (!since.empty()) {
    args.push_back("--since=" + since);
  }
  if (!filter.empty()) {
    // The = form, so a pattern starting with "-" is not read as an option.
    args.push_back("--filter-pattern=" + filter);
  }
  aws::AwsCliRunner::Options options = OptionsFor(profile, region);
  options.timeout = kTailTimeout;
  // The page keeps a 10,000-line ring (PANEL-R3 AC2); the browser keeps
  // nothing, so a long tail has no cap here.
  options.max_output_bytes = std::numeric_limits<size_t>::max();
  tail_run_ = StartRun(std::move(args), std::move(options), std::move(observer));
  response->status = mojom::RunStatus::kStarted;
  response->run_id = tail_run_;
  std::move(callback).Run(std::move(response));
}

void AwsPanelHandler::GetCost(const std::string& profile,
                              bool force_refresh,
                              GetCostCallback callback) {
  if (!cli_ready()) {
    auto report = mojom::CostReport::New();
    report->status = mojom::CostStatus::kNoCli;
    std::move(callback).Run(std::move(report));
    return;
  }
  if (!IsValidTarget(profile, std::string())) {
    auto report = mojom::CostReport::New();
    report->status = mojom::CostStatus::kError;
    report->message = "Unknown profile.";
    std::move(callback).Run(std::move(report));
    return;
  }
  aws::AwsProfileService* profiles =
      aws::AwsProfileServiceFactory::GetForProfile(profile_);
  const std::string name = profile.empty() ? "default" : profile;
  const aws::AwsProfile* target =
      profiles && profiles->loaded() ? profiles->FindProfile(name) : nullptr;
  // Per account (PANEL-R4 AC1); by profile when the account is not known.
  const std::string cache_key = target && !target->account_id.empty()
                                    ? target->account_id
                                    : "profile:" + name;
  if (!force_refresh) {
    const base::DictValue& cache =
        profile_->GetPrefs()->GetDict(aws::kCostCachePref);
    if (const base::DictValue* entry = cache.FindDict(cache_key)) {
      const base::Time fetched = base::Time::FromMillisecondsSinceUnixEpoch(
          entry->FindDouble("fetched").value_or(0));
      const base::TimeDelta age = base::Time::Now() - fetched;
      if (age >= base::TimeDelta() && age < kCostCacheTtl) {
        std::move(callback).Run(CostFromDict(*entry));
        return;
      }
    }
  }

  // Cost Explorer dates are UTC; End is exclusive.
  const base::Time now = base::Time::Now();
  base::Time::Exploded today;
  now.UTCExplode(&today);
  base::Time::Exploded tomorrow;
  (now + base::Days(1)).UTCExplode(&tomorrow);
  base::Time::Exploded month_start = today;
  month_start.day_of_month = 1;
  base::Time::Exploded next_month = month_start;
  next_month.month = today.month == 12 ? 1 : today.month + 1;
  next_month.year = today.month == 12 ? today.year + 1 : today.year;

  std::vector<std::string> args = {
      "ce",
      "get-cost-and-usage",
      "--time-period",
      "Start=" + DateString(month_start) + ",End=" + DateString(tomorrow),
      "--granularity",
      "MONTHLY",
      "--metrics",
      "UnblendedCost",
      "--group-by",
      "Type=DIMENSION,Key=SERVICE",
      "--output",
      "json"};
  aws::AwsCliRunner::Options options = OptionsFor(profile, kCostRegion);
  options.timeout = kQueryTimeout;
  options.max_output_bytes = kQueryOutputCap;
  Collect(*runner_, std::move(args), options,
          base::BindOnce(&AwsPanelHandler::OnCostAndUsage,
                         weak_factory_.GetWeakPtr(), cache_key, options,
                         DateString(tomorrow), DateString(next_month),
                         std::move(callback)));
}

mojom::CostReportPtr AwsPanelHandler::CostError(const std::string& err) {
  auto report = mojom::CostReport::New();
  if (err.find("AccessDenied") != std::string::npos ||
      err.find("not authorized") != std::string::npos) {
    report->status = mojom::CostStatus::kAccessDenied;
    report->message = kAccessDeniedMessage;
  } else {
    report->status = mojom::CostStatus::kError;
    report->message = ShortCliError(err);
  }
  return report;
}

void AwsPanelHandler::OnCostAndUsage(std::string cache_key,
                                     aws::AwsCliRunner::Options options,
                                     std::string forecast_start,
                                     std::string forecast_end,
                                     GetCostCallback callback,
                                     aws::AwsCliRunner::Result result,
                                     std::string out,
                                     std::string err) {
  if (!result.launched || result.exit_code != 0) {
    std::move(callback).Run(CostError(err));
    return;
  }
  std::optional<CostFigures> figures = ParseCostAndUsage(out);
  if (!figures) {
    auto report = mojom::CostReport::New();
    report->status = mojom::CostStatus::kError;
    report->message = "Cost Explorer returned something unexpected.";
    std::move(callback).Run(std::move(report));
    return;
  }
  if (forecast_start >= forecast_end) {
    // The last day of the month: nothing left to forecast.
    OnCostForecast(cache_key, std::move(*figures), std::move(callback),
                   aws::AwsCliRunner::Result(), std::string(), std::string());
    return;
  }
  std::vector<std::string> args = {
      "ce",
      "get-cost-forecast",
      "--time-period",
      "Start=" + forecast_start + ",End=" + forecast_end,
      "--metric",
      "UNBLENDED_COST",
      "--granularity",
      "MONTHLY",
      "--output",
      "json"};
  Collect(*runner_, std::move(args), std::move(options),
          base::BindOnce(&AwsPanelHandler::OnCostForecast,
                         weak_factory_.GetWeakPtr(), cache_key,
                         std::move(*figures), std::move(callback)));
}

void AwsPanelHandler::OnCostForecast(std::string cache_key,
                                     CostFigures figures,
                                     GetCostCallback callback,
                                     aws::AwsCliRunner::Result result,
                                     std::string out,
                                     std::string err) {
  auto report = mojom::CostReport::New();
  report->status = mojom::CostStatus::kOk;
  report->currency = figures.currency.empty() ? "USD" : figures.currency;
  report->month_to_date = figures.month_to_date;
  // A missing forecast (new accounts have none) still shows month to date.
  if (result.launched && result.exit_code == 0) {
    if (std::optional<double> rest = ParseCostForecast(out)) {
      report->has_forecast = true;
      report->forecast_month_end = figures.month_to_date + *rest;
    }
  }
  for (auto& [service, amount] : figures.top_services) {
    report->top_services.push_back(mojom::ServiceCost::New(service, amount));
  }
  report->fetched_at = base::Time::Now().InMillisecondsFSinceUnixEpoch();
  report->from_cache = false;
  ScopedDictPrefUpdate update(profile_->GetPrefs(), aws::kCostCachePref);
  update->Set(cache_key, CostToDict(*report));
  std::move(callback).Run(std::move(report));
}

}  // namespace bhahma::aws_panel
