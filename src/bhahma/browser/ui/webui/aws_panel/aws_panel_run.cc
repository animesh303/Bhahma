// Copyright 2026 The Bhahma Authors.

#include "bhahma/browser/ui/webui/aws_panel/aws_panel_run.h"

#include <utility>

#include "base/functional/bind.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "base/task/sequenced_task_runner.h"

namespace bhahma::aws_panel {

std::string TakeUtf8(std::string& buffer, bool final) {
  size_t cut = buffer.size();
  if (!final) {
    // Step back over an incomplete trailing sequence (at most 3 bytes).
    for (size_t back = 1; back <= 3 && back <= buffer.size(); ++back) {
      const unsigned char c =
          static_cast<unsigned char>(buffer[buffer.size() - back]);
      if ((c & 0xC0) == 0x80) {
        continue;  // Continuation byte; keep looking for the lead byte.
      }
      size_t needed = 1;
      if ((c & 0xE0) == 0xC0) {
        needed = 2;
      } else if ((c & 0xF0) == 0xE0) {
        needed = 3;
      } else if ((c & 0xF8) == 0xF0) {
        needed = 4;
      }
      if (needed > back) {
        cut = buffer.size() - back;
      }
      break;
    }
  }
  std::string out = buffer.substr(0, cut);
  buffer.erase(0, cut);
  if (!base::IsStringUTF8AllowingNoncharacters(out)) {
    out = base::UTF16ToUTF8(base::UTF8ToUTF16(out));
  }
  return out;
}

PanelRun::PanelRun(uint32_t run_id,
                   mojo::PendingRemote<mojom::RunObserver> observer,
                   FinishedCallback on_finished)
    : run_id_(run_id),
      observer_(std::move(observer)),
      on_finished_(std::move(on_finished)) {
  observer_.set_disconnect_handler(base::BindOnce(
      &PanelRun::OnObserverDisconnected, weak_factory_.GetWeakPtr()));
}

PanelRun::~PanelRun() = default;

void PanelRun::Start(aws::AwsCliRunner& runner,
                     std::vector<std::string> args,
                     aws::AwsCliRunner::Options options) {
  job_ = runner.Run(
      std::move(args), std::move(options),
      base::BindRepeating(&PanelRun::OnOutput, weak_factory_.GetWeakPtr()),
      base::BindOnce(&PanelRun::OnDone, weak_factory_.GetWeakPtr()));
}

void PanelRun::Cancel() {
  if (job_) {
    job_->Cancel();
  }
}

void PanelRun::OnOutput(aws::AwsCliRunner::Stream stream, std::string chunk) {
  (stream == aws::AwsCliRunner::Stream::kStdout ? pending_out_ : pending_err_)
      .append(chunk);
  if (pending_out_.size() + pending_err_.size() >= kBatchBytes) {
    Flush(/*final=*/false);
  } else if (!flush_timer_.IsRunning()) {
    flush_timer_.Start(FROM_HERE, kBatchInterval,
                       base::BindOnce(&PanelRun::Flush, base::Unretained(this),
                                      /*final=*/false));
  }
}

void PanelRun::Flush(bool final) {
  flush_timer_.Stop();
  if (!observer_) {
    pending_out_.clear();
    pending_err_.clear();
    return;
  }
  if (std::string out = TakeUtf8(pending_out_, final); !out.empty()) {
    observer_->OnOutput(/*is_stderr=*/false, std::move(out));
  }
  if (std::string err = TakeUtf8(pending_err_, final); !err.empty()) {
    observer_->OnOutput(/*is_stderr=*/true, std::move(err));
  }
}

void PanelRun::OnDone(aws::AwsCliRunner::Result result) {
  Flush(/*final=*/true);
  if (observer_) {
    auto mojo_result = mojom::RunResult::New();
    mojo_result->launched = result.launched;
    mojo_result->exit_code = result.exit_code;
    mojo_result->cancelled = result.cancelled;
    mojo_result->timed_out = result.timed_out;
    mojo_result->truncated = result.truncated;
    observer_->OnExit(std::move(mojo_result));
  }
  Finish();
}

void PanelRun::OnObserverDisconnected() {
  // The page went away or gave up on this run: nobody sees the output.
  Cancel();
  observer_.reset();
}

void PanelRun::Finish() {
  if (on_finished_) {
    base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
        FROM_HERE, base::BindOnce(std::move(on_finished_), run_id_));
  }
}

}  // namespace bhahma::aws_panel
