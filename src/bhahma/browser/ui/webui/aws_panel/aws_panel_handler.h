// Copyright 2026 The Bhahma Authors.
//
// The AWS side panel's browser side (PANEL-R1 to PANEL-R5, GUARD-R4). One
// per open panel: it owns every process the panel started, so closing the
// panel (destroying the WebUI) kills them (PANEL-R1 AC2).
//
// Every command is `aws` with an argv vector (C5, PANEL-R2 AC1). The profile
// and region go in AWS_PROFILE / AWS_REGION, never credentials; AWS_PAGER is
// empty so the CLI never waits on a pager.

#ifndef BHAHMA_BROWSER_UI_WEBUI_AWS_PANEL_AWS_PANEL_HANDLER_H_
#define BHAHMA_BROWSER_UI_WEBUI_AWS_PANEL_AWS_PANEL_HANDLER_H_

#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "base/callback_list.h"
#include "base/files/file_path.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#include "base/scoped_observation.h"
#include "base/time/time.h"
#include "bhahma/browser/aws/aws_cli_runner.h"
#include "bhahma/browser/aws/aws_profile_service.h"
#include "bhahma/browser/ui/webui/aws_panel/aws_panel.mojom.h"
#include "mojo/public/cpp/bindings/pending_receiver.h"
#include "mojo/public/cpp/bindings/receiver.h"
#include "mojo/public/cpp/bindings/remote.h"

class BrowserWindowInterface;
class Profile;
class TopChromeWebUIController;

namespace content {
class WebContents;
}

namespace bhahma::aws_panel {

class PanelRun;

// PANEL-R2 AC5.
inline constexpr size_t kCliOutputCap = 5 * 1024 * 1024;
// PANEL-R4 AC1.
inline constexpr base::TimeDelta kCostCacheTtl = base::Hours(6);
// History key for tabs outside a container.
inline constexpr char kNoContainerKey[] = "none";

// Parsed Cost Explorer output (PANEL-R4), for the handler and its tests.
struct CostFigures {
  std::string currency;
  double month_to_date = 0;
  std::vector<std::pair<std::string, double>> top_services;  // Largest first.
};
std::optional<CostFigures> ParseCostAndUsage(const std::string& json);
// The forecast's Total.Amount.
std::optional<double> ParseCostForecast(const std::string& json);
// Log group names in `aws logs describe-log-groups` output.
std::vector<std::string> ParseLogGroups(const std::string& json);
// A short message for a failed CLI run, from its stderr: the first non-empty
// line, at most 200 characters.
std::string ShortCliError(const std::string& stderr_text);

class AwsPanelHandler : public mojom::PageHandler,
                        public aws::AwsProfileService::Observer {
 public:
  AwsPanelHandler(TopChromeWebUIController* webui_controller,
                  content::WebContents* panel_contents,
                  mojo::PendingReceiver<mojom::PageHandler> receiver);
  AwsPanelHandler(const AwsPanelHandler&) = delete;
  AwsPanelHandler& operator=(const AwsPanelHandler&) = delete;
  ~AwsPanelHandler() override;

  // mojom::PageHandler:
  void SetPage(mojo::PendingRemote<mojom::Page> page) override;
  void GetState(GetStateCallback callback) override;
  void RecheckCli(RecheckCliCallback callback) override;
  void ShowUI() override;
  void RunCli(const std::string& input,
              const std::string& profile,
              const std::string& region,
              bool confirmed,
              mojo::PendingRemote<mojom::RunObserver> observer,
              RunCliCallback callback) override;
  void Cancel(uint32_t run_id) override;
  void ListLogGroups(const std::string& profile,
                     const std::string& region,
                     const std::string& prefix,
                     ListLogGroupsCallback callback) override;
  void StartTail(const std::string& profile,
                 const std::string& region,
                 const std::string& group,
                 const std::string& filter,
                 const std::string& since,
                 mojo::PendingRemote<mojom::RunObserver> observer,
                 StartTailCallback callback) override;
  void GetCost(const std::string& profile,
               bool force_refresh,
               GetCostCallback callback) override;

  // aws::AwsProfileService::Observer:
  void OnAwsProfilesChanged() override;

  // Runs (CLI and tail) still alive, for tests.
  size_t run_count_for_testing() const { return runs_.size(); }
  // Pretends the active tab is `contents` (tests without a side panel).
  void SetActiveContentsForTesting(content::WebContents* contents);

 private:
  struct Collected;
  using CollectCallback =
      base::OnceCallback<void(aws::AwsCliRunner::Result result,
                              std::string out,
                              std::string err)>;

  // PANEL-R5: finds aws.exe and reads its version, once (or on recheck).
  void StartCliCheck();
  void OnCliFound(std::optional<base::FilePath> exe);
  void OnCliVersion(base::FilePath exe,
                    aws::AwsCliRunner::Result result,
                    std::string out,
                    std::string err);
  void MaybeAnswerState();
  mojom::PanelStatePtr BuildState();
  std::vector<mojom::ProfilePtr> BuildProfiles();
  mojom::CliStatusPtr CliStatus() const;
  bool cli_ready() const;

  // The window this panel belongs to and its active tab.
  BrowserWindowInterface* GetWindow();
  content::WebContents* GetActiveContents();
  void WatchWindow();
  void OnActiveTabChanged(BrowserWindowInterface* window);
  mojom::ActiveContainerPtr BuildActive();
  std::string HistoryKey();
  std::vector<std::string> GetHistory(const std::string& key);
  void SaveHistory(const std::string& key,
                   const std::vector<std::string>& args);

  // Validates `profile` (empty or known) and `region`.
  bool IsValidTarget(const std::string& profile, const std::string& region);
  aws::AwsCliRunner::Options OptionsFor(const std::string& profile,
                                        const std::string& region);
  uint32_t StartRun(std::vector<std::string> args,
                    aws::AwsCliRunner::Options options,
                    mojo::PendingRemote<mojom::RunObserver> observer);
  void OnRunFinished(uint32_t run_id);
  // Runs a command and collects its output (log groups, cost).
  void Collect(aws::AwsCliRunner& runner,
               std::vector<std::string> args,
               aws::AwsCliRunner::Options options,
               CollectCallback callback);
  void OnCollected(uint32_t id, aws::AwsCliRunner::Result result);

  void OnLogGroups(std::string prefix,
                   ListLogGroupsCallback callback,
                   aws::AwsCliRunner::Result result,
                   std::string out,
                   std::string err);
  void OnCostAndUsage(std::string cache_key,
                      aws::AwsCliRunner::Options options,
                      std::string forecast_start,
                      std::string forecast_end,
                      GetCostCallback callback,
                      aws::AwsCliRunner::Result result,
                      std::string out,
                      std::string err);
  void OnCostForecast(std::string cache_key,
                      CostFigures figures,
                      GetCostCallback callback,
                      aws::AwsCliRunner::Result result,
                      std::string out,
                      std::string err);
  mojom::CostReportPtr CostError(const std::string& err);

  const raw_ptr<TopChromeWebUIController> webui_controller_;
  const raw_ptr<content::WebContents> panel_contents_;
  const raw_ptr<Profile> profile_;
  mojo::Receiver<mojom::PageHandler> receiver_;
  mojo::Remote<mojom::Page> page_;

  // PANEL-R5.
  bool cli_check_started_ = false;
  bool cli_check_done_ = false;
  mojom::CliState cli_state_ = mojom::CliState::kChecking;
  std::string cli_version_;
  std::unique_ptr<aws::AwsCliRunner> runner_;
  // Runs `aws --version` while the check is in progress.
  std::unique_ptr<aws::AwsCliRunner> probe_runner_;
  std::vector<GetStateCallback> waiting_state_;
  std::vector<RecheckCliCallback> waiting_recheck_;

  base::ScopedObservation<aws::AwsProfileService,
                          aws::AwsProfileService::Observer>
      profiles_observation_{this};

  raw_ptr<BrowserWindowInterface> window_ = nullptr;
  base::CallbackListSubscription active_tab_subscription_;
  raw_ptr<content::WebContents> active_for_testing_ = nullptr;
  std::string active_profile_;

  uint32_t next_run_id_ = 1;
  std::map<uint32_t, std::unique_ptr<PanelRun>> runs_;
  // The CLI run and the log tail; 0 when none (PANEL-R2, PANEL-R3).
  uint32_t cli_run_ = 0;
  uint32_t tail_run_ = 0;
  // Output collectors for describe-log-groups and Cost Explorer.
  std::map<uint32_t, std::unique_ptr<Collected>> collected_;

  base::WeakPtrFactory<AwsPanelHandler> weak_factory_{this};
};

}  // namespace bhahma::aws_panel

#endif  // BHAHMA_BROWSER_UI_WEBUI_AWS_PANEL_AWS_PANEL_HANDLER_H_
