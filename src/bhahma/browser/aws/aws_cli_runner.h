// Copyright 2026 The Bhahma Authors.
//
// AwsCliRunner (CONT-T5, shared with PANEL): runs the AWS CLI v2 and streams
// its output.
//
// Rules (constraint C5, CONT-R1):
//   - Only `aws` runs: the executable must be named aws.exe. Arguments are an
//     argv vector passed to CreateProcess, never a shell, so no argument can
//     add a command.
//   - Nothing the CLI prints is logged: callers get it, and decide.
//   - Every run has a timeout, and Cancel() or destroying the Job kills the
//     process and anything it started (a Windows job object).
//   - Callers check AWS mode before creating a runner; the runner itself
//     counts launches so the AWS-mode-off test can assert there were none.

#ifndef BHAHMA_BROWSER_AWS_AWS_CLI_RUNNER_H_
#define BHAHMA_BROWSER_AWS_AWS_CLI_RUNNER_H_

#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "base/environment.h"
#include "base/files/file_path.h"
#include "base/functional/callback.h"
#include "base/memory/scoped_refptr.h"
#include "base/memory/weak_ptr.h"
#include "base/sequence_checker.h"
#include "base/time/time.h"

namespace bhahma::aws {

class AwsCliRunner {
 public:
  enum class Stream { kStdout, kStderr };

  struct Options {
    base::TimeDelta timeout = base::Seconds(60);
    // Output past this many bytes (both streams together) is dropped and the
    // result is marked truncated. The process still runs to the end.
    size_t max_output_bytes = 4 * 1024 * 1024;
    // Added to (or replacing) the inherited environment, e.g. AWS_PROFILE,
    // AWS_REGION and AWS_PAGER="" for the side panel (PANEL-R2). Never put
    // credentials here.
    base::EnvironmentMap environment;
  };

  struct Result {
    bool launched = false;
    int exit_code = -1;
    bool timed_out = false;
    bool cancelled = false;
    bool truncated = false;
  };

  using OutputCallback =
      base::RepeatingCallback<void(Stream stream, std::string chunk)>;
  using DoneCallback = base::OnceCallback<void(Result result)>;

  // A running command. Destroying it cancels the command; no callback runs
  // after that.
  class Job {
   public:
    Job(const Job&) = delete;
    Job& operator=(const Job&) = delete;
    ~Job();

    // Kills the process. The DoneCallback still runs, with cancelled = true.
    void Cancel();

    // Shared with the pool tasks; an implementation detail.
    class Core;

   private:
    friend class AwsCliRunner;
    Job();
    void OnOutput(Stream stream, std::string chunk);
    void OnStreamClosed();
    void OnExited(int exit_code, bool timed_out);
    void MaybeFinish();

    scoped_refptr<Core> core_;
    OutputCallback on_output_;
    DoneCallback on_done_;
    size_t output_bytes_ = 0;
    size_t max_output_bytes_ = 0;
    int open_streams_ = 2;
    bool exited_ = false;
    Result result_;
    SEQUENCE_CHECKER(sequence_checker_);
    base::WeakPtrFactory<Job> weak_factory_{this};
  };

  // aws.exe from, in order: this process's PATH; the user's and the
  // machine's PATH as now saved in the registry (the process may have started
  // before the CLI was installed); the per-user installer's folder
  // (%LOCALAPPDATA%\Programs\Amazon\AWSCLIV2); the all-users installer's
  // folder (Program Files). Nullopt if none has it. Blocking: call off the UI
  // thread.
  static std::optional<base::FilePath> FindAwsExecutable();

  // The first `dir\aws.exe` that exists, for `dir` in a ';'-separated list.
  static std::optional<base::FilePath> FindAwsInPathList(
      std::wstring_view path_list);

  // Makes FindAwsExecutable() look only on this process's PATH, so a test with an empty
  // PATH sees no CLI even where the real one is installed (PANEL-R5 AC1).
  static void SetPathOnlyForTesting(bool path_only);

  // `aws_exe` must be named aws.exe (checked by Run()).
  explicit AwsCliRunner(base::FilePath aws_exe);
  AwsCliRunner(const AwsCliRunner&) = delete;
  AwsCliRunner& operator=(const AwsCliRunner&) = delete;
  ~AwsCliRunner();

  // Starts `aws <args...>`. Returns null, after posting `on_done` with
  // launched = false, if the executable is not aws.exe or cannot start.
  // Callbacks run on the calling sequence.
  std::unique_ptr<Job> Run(std::vector<std::string> args,
                           Options options,
                           OutputCallback on_output,
                           DoneCallback on_done);

  // Process launches by any runner since startup.
  static int launch_count_for_testing();

 private:
  const base::FilePath aws_exe_;
};

}  // namespace bhahma::aws

#endif  // BHAHMA_BROWSER_AWS_AWS_CLI_RUNNER_H_
