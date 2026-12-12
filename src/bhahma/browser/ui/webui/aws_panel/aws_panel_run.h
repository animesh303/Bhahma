// Copyright 2026 The Bhahma Authors.
//
// One streaming AWS CLI run of the side panel (a CLI command or a log tail):
// forwards the runner's output to the page's RunObserver in batches (every
// 100 ms, or once 16 KB are waiting), always as valid UTF-8. Destroying it
// kills the process (PANEL-R1 AC2); so does the page dropping the observer.

#ifndef BHAHMA_BROWSER_UI_WEBUI_AWS_PANEL_AWS_PANEL_RUN_H_
#define BHAHMA_BROWSER_UI_WEBUI_AWS_PANEL_AWS_PANEL_RUN_H_

#include <memory>
#include <string>
#include <vector>

#include "base/functional/callback.h"
#include "base/memory/weak_ptr.h"
#include "base/timer/timer.h"
#include "bhahma/browser/aws/aws_cli_runner.h"
#include "bhahma/browser/ui/webui/aws_panel/aws_panel.mojom.h"
#include "mojo/public/cpp/bindings/pending_remote.h"
#include "mojo/public/cpp/bindings/remote.h"

namespace bhahma::aws_panel {

inline constexpr base::TimeDelta kBatchInterval = base::Milliseconds(100);
inline constexpr size_t kBatchBytes = 16 * 1024;

// Returns the longest prefix of `buffer` that does not end inside a UTF-8
// sequence (all of it if `final`), removing it from `buffer`, with invalid
// bytes replaced by U+FFFD.
std::string TakeUtf8(std::string& buffer, bool final);

class PanelRun {
 public:
  // Runs after OnExit was sent (or the observer went away), on a fresh task,
  // so the owner may destroy the run from it.
  using FinishedCallback = base::OnceCallback<void(uint32_t run_id)>;

  PanelRun(uint32_t run_id,
           mojo::PendingRemote<mojom::RunObserver> observer,
           FinishedCallback on_finished);
  PanelRun(const PanelRun&) = delete;
  PanelRun& operator=(const PanelRun&) = delete;
  ~PanelRun();

  // Returns false if the runner refused (on_finished still runs).
  void Start(aws::AwsCliRunner& runner,
             std::vector<std::string> args,
             aws::AwsCliRunner::Options options);
  // Kills the process; OnExit follows with cancelled = true.
  void Cancel();

  uint32_t run_id() const { return run_id_; }

 private:
  void OnOutput(aws::AwsCliRunner::Stream stream, std::string chunk);
  void OnDone(aws::AwsCliRunner::Result result);
  void Flush(bool final);
  void OnObserverDisconnected();
  void Finish();

  const uint32_t run_id_;
  mojo::Remote<mojom::RunObserver> observer_;
  FinishedCallback on_finished_;
  std::unique_ptr<aws::AwsCliRunner::Job> job_;
  std::string pending_out_;
  std::string pending_err_;
  base::OneShotTimer flush_timer_;
  base::WeakPtrFactory<PanelRun> weak_factory_{this};
};

}  // namespace bhahma::aws_panel

#endif  // BHAHMA_BROWSER_UI_WEBUI_AWS_PANEL_AWS_PANEL_RUN_H_
