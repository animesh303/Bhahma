// Copyright 2026 The Bhahma Authors.

#include "bhahma/browser/aws/aws_cli_runner.h"

#include <atomic>
#include <utility>

#include "base/environment.h"
#include "base/base_paths.h"
#include "base/files/file_util.h"
#include "base/path_service.h"
#include "base/functional/bind.h"
#include "base/memory/ptr_util.h"
#include "base/process/launch.h"
#include "base/process/process.h"
#include "base/strings/string_split.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "base/synchronization/lock.h"
#include "base/task/sequenced_task_runner.h"
#include "base/task/thread_pool.h"
#include "base/threading/scoped_blocking_call.h"
#include "build/build_config.h"

#if BUILDFLAG(IS_WIN)
#include <windows.h>

#include "base/win/registry.h"
#include "base/win/scoped_handle.h"
#endif

namespace bhahma::aws {
namespace {

std::atomic<int> g_launch_count{0};

constexpr base::FilePath::CharType kAwsExeName[] = FILE_PATH_LITERAL("aws.exe");

bool IsAwsExecutable(const base::FilePath& path) {
  return base::FilePath::CompareEqualIgnoreCase(path.BaseName().value(),
                                                kAwsExeName);
}

#if BUILDFLAG(IS_WIN)
// Quotes one argument so CommandLineToArgvW (which the CLI's runtime uses)
// gives it back unchanged.
std::wstring QuoteArg(const std::wstring& arg) {
  if (!arg.empty() && arg.find_first_of(L" \t\n\v\"") == std::wstring::npos) {
    return arg;
  }
  std::wstring out = L"\"";
  size_t backslashes = 0;
  for (wchar_t c : arg) {
    if (c == L'\\') {
      ++backslashes;
      continue;
    }
    if (c == L'"') {
      out.append(backslashes * 2 + 1, L'\\');
    } else {
      out.append(backslashes, L'\\');
    }
    backslashes = 0;
    out.push_back(c);
  }
  out.append(backslashes * 2, L'\\');
  out.push_back(L'"');
  return out;
}
#endif

}  // namespace

// State shared between the Job (calling sequence) and the pool tasks.
class AwsCliRunner::Job::Core : public base::RefCountedThreadSafe<Core> {
 public:
  explicit Core(scoped_refptr<base::SequencedTaskRunner> origin)
      : origin_(std::move(origin)) {}

  void Cancel() {
    base::AutoLock lock(lock_);
    cancelled_ = true;
#if BUILDFLAG(IS_WIN)
    if (job_.is_valid()) {
      ::TerminateJobObject(job_.get(), 1);
    }
#endif
  }

  bool cancelled() {
    base::AutoLock lock(lock_);
    return cancelled_;
  }

#if BUILDFLAG(IS_WIN)
  // Returns false if Cancel() came first (the caller then kills the job).
  bool SetJob(base::win::ScopedHandle job) {
    base::AutoLock lock(lock_);
    job_ = std::move(job);
    return !cancelled_;
  }
  void KillJob() {
    base::AutoLock lock(lock_);
    if (job_.is_valid()) {
      ::TerminateJobObject(job_.get(), 1);
    }
  }
#endif

  const scoped_refptr<base::SequencedTaskRunner>& origin() { return origin_; }

 private:
  friend class base::RefCountedThreadSafe<Core>;
  ~Core() = default;

  const scoped_refptr<base::SequencedTaskRunner> origin_;
  base::Lock lock_;
  bool cancelled_ = false;
#if BUILDFLAG(IS_WIN)
  // Closing it kills every process in it (JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE).
  base::win::ScopedHandle job_;
#endif
};

namespace {

using Core = AwsCliRunner::Job::Core;
using OnOutput =
    base::RepeatingCallback<void(AwsCliRunner::Stream, std::string)>;
using OnClosed = base::RepeatingClosure;
using OnExited = base::OnceCallback<void(bool launched, int, bool)>;

#if BUILDFLAG(IS_WIN)
void ReadPipe(base::win::ScopedHandle pipe,
              AwsCliRunner::Stream stream,
              scoped_refptr<Core> core,
              OnOutput on_output,
              OnClosed on_closed) {
  char buffer[4096];
  while (true) {
    DWORD read = 0;
    BOOL ok;
    {
      base::ScopedBlockingCall blocking(FROM_HERE,
                                        base::BlockingType::WILL_BLOCK);
      ok = ::ReadFile(pipe.get(), buffer, sizeof(buffer), &read, nullptr);
    }
    if (!ok || read == 0) {
      break;
    }
    core->origin()->PostTask(
        FROM_HERE,
        base::BindOnce(on_output, stream, std::string(buffer, read)));
  }
  core->origin()->PostTask(FROM_HERE, on_closed);
}

bool CreateInheritablePipe(base::win::ScopedHandle* read_end,
                           base::win::ScopedHandle* write_end) {
  SECURITY_ATTRIBUTES attributes = {sizeof(attributes), nullptr, TRUE};
  HANDLE read = nullptr;
  HANDLE write = nullptr;
  if (!::CreatePipe(&read, &write, &attributes, 0)) {
    return false;
  }
  read_end->Set(read);
  write_end->Set(write);
  // Only the child's end is inherited.
  return ::SetHandleInformation(read, HANDLE_FLAG_INHERIT, 0);
}
#endif

void LaunchAndWait(base::FilePath aws_exe,
                   std::vector<std::string> args,
                   base::TimeDelta timeout,
                   base::EnvironmentMap environment,
                   scoped_refptr<Core> core,
                   OnOutput on_output,
                   OnClosed on_closed,
                   OnExited on_exited) {
#if BUILDFLAG(IS_WIN)
  auto fail = [&] {
    core->origin()->PostTask(FROM_HERE,
                             base::BindOnce(std::move(on_exited), false, -1,
                                            false));
  };
  if (core->cancelled()) {
    return fail();
  }

  base::win::ScopedHandle out_read, out_write, err_read, err_write;
  if (!CreateInheritablePipe(&out_read, &out_write) ||
      !CreateInheritablePipe(&err_read, &err_write)) {
    return fail();
  }
  SECURITY_ATTRIBUTES inherit = {sizeof(inherit), nullptr, TRUE};
  base::win::ScopedHandle null_in(::CreateFileW(
      L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &inherit,
      OPEN_EXISTING, 0, nullptr));
  base::win::ScopedHandle job(::CreateJobObject(nullptr, nullptr));
  if (!null_in.is_valid() || !job.is_valid() ||
      !base::SetJobObjectLimitFlags(job.get(),
                                    JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE)) {
    return fail();
  }

  std::wstring command_line = QuoteArg(aws_exe.value());
  for (const std::string& arg : args) {
    command_line += L" " + QuoteArg(base::UTF8ToWide(arg));
  }

  base::LaunchOptions options;
  options.start_hidden = true;
  options.stdin_handle = null_in.get();
  options.stdout_handle = out_write.get();
  options.stderr_handle = err_write.get();
  options.handles_to_inherit = {null_in.get(), out_write.get(),
                                err_write.get()};
  options.job_handle = job.get();
  options.environment = std::move(environment);

  ++g_launch_count;
  base::Process process = base::LaunchProcess(command_line, options);
  // The child has its copies now; closing ours lets the reads end at exit.
  out_write.Close();
  err_write.Close();
  null_in.Close();
  if (!process.IsValid()) {
    return fail();
  }
  if (!core->SetJob(std::move(job))) {
    core->KillJob();
  }

  base::ThreadPool::PostTask(
      FROM_HERE, {base::MayBlock(), base::TaskPriority::USER_VISIBLE},
      base::BindOnce(&ReadPipe, std::move(out_read),
                     AwsCliRunner::Stream::kStdout, core, on_output,
                     on_closed));
  base::ThreadPool::PostTask(
      FROM_HERE, {base::MayBlock(), base::TaskPriority::USER_VISIBLE},
      base::BindOnce(&ReadPipe, std::move(err_read),
                     AwsCliRunner::Stream::kStderr, core, on_output,
                     on_closed));

  int exit_code = -1;
  bool timed_out = false;
  if (!process.WaitForExitWithTimeout(timeout, &exit_code)) {
    timed_out = true;
    core->KillJob();
    process.WaitForExitWithTimeout(base::Seconds(10), &exit_code);
  }
  core->origin()->PostTask(FROM_HERE, base::BindOnce(std::move(on_exited),
                                                     true, exit_code,
                                                     timed_out));
#else
  // Bhahma's AWS features ship on Windows first (the build box); other
  // platforms report a launch failure.
  core->origin()->PostTask(
      FROM_HERE, base::BindOnce(std::move(on_exited), false, -1, false));
#endif
}

}  // namespace

AwsCliRunner::Job::Job() = default;

AwsCliRunner::Job::~Job() {
  if (core_) {
    core_->Cancel();
  }
}

void AwsCliRunner::Job::Cancel() {
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
  result_.cancelled = true;
  core_->Cancel();
}

void AwsCliRunner::Job::OnOutput(Stream stream, std::string chunk) {
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
  if (output_bytes_ >= max_output_bytes_) {
    result_.truncated = true;
    return;
  }
  if (output_bytes_ + chunk.size() > max_output_bytes_) {
    chunk.resize(max_output_bytes_ - output_bytes_);
    result_.truncated = true;
  }
  output_bytes_ += chunk.size();
  if (on_output_) {
    on_output_.Run(stream, std::move(chunk));
  }
}

void AwsCliRunner::Job::OnStreamClosed() {
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
  --open_streams_;
  MaybeFinish();
}

void AwsCliRunner::Job::OnExited(int exit_code, bool timed_out) {
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
  exited_ = true;
  result_.exit_code = exit_code;
  result_.timed_out = timed_out;
  MaybeFinish();
}

void AwsCliRunner::Job::MaybeFinish() {
  // Done once the process exited and both pipes are drained, so no output
  // arrives after the DoneCallback.
  if (!exited_ || (result_.launched && open_streams_ > 0) || !on_done_) {
    return;
  }
  std::move(on_done_).Run(result_);
}

// static
namespace {
bool g_path_only_for_testing = false;
}  // namespace

// static
void AwsCliRunner::SetPathOnlyForTesting(bool path_only) {
  g_path_only_for_testing = path_only;
}

// static
std::optional<base::FilePath> AwsCliRunner::FindAwsInPathList(
    std::wstring_view path_list) {
  for (std::wstring_view dir : base::SplitStringPiece(
           path_list, L";", base::TRIM_WHITESPACE, base::SPLIT_WANT_NONEMPTY)) {
    // PATH entries are sometimes quoted.
    base::FilePath candidate =
        base::FilePath(base::TrimString(dir, L"\"", base::TRIM_ALL))
            .Append(kAwsExeName);
    if (base::PathExists(candidate)) {
      return candidate;
    }
  }
  return std::nullopt;
}

// static
std::optional<base::FilePath> AwsCliRunner::FindAwsExecutable() {
  base::ScopedBlockingCall blocking(FROM_HERE, base::BlockingType::MAY_BLOCK);
  std::unique_ptr<base::Environment> env = base::Environment::Create();
  if (std::optional<std::string> path = env->GetVar("PATH")) {
    if (auto found = FindAwsInPathList(base::UTF8ToWide(*path))) {
      return found;
    }
  }
#if BUILDFLAG(IS_WIN)
  if (g_path_only_for_testing) {
    return std::nullopt;
  }
  // PATH as saved now. RegKey::ReadValue expands REG_EXPAND_SZ values.
  const struct {
    HKEY root;
    const wchar_t* key;
  } kSavedPaths[] = {
      {HKEY_CURRENT_USER, L"Environment"},
      {HKEY_LOCAL_MACHINE,
       L"SYSTEM\\CurrentControlSet\\Control\\Session Manager\\Environment"},
  };
  for (const auto& saved : kSavedPaths) {
    base::win::RegKey key(saved.root, saved.key, KEY_QUERY_VALUE);
    std::wstring value;
    if (key.Valid() && key.ReadValue(L"Path", &value) == ERROR_SUCCESS) {
      if (auto found = FindAwsInPathList(value)) {
        return found;
      }
    }
  }
  base::FilePath local_app_data;
  if (base::PathService::Get(base::DIR_LOCAL_APP_DATA, &local_app_data)) {
    base::FilePath per_user = local_app_data.Append(
        FILE_PATH_LITERAL("Programs\\Amazon\\AWSCLIV2\\aws.exe"));
    if (base::PathExists(per_user)) {
      return per_user;
    }
  }
  base::FilePath installer_default(
      FILE_PATH_LITERAL("C:\\Program Files\\Amazon\\AWSCLIV2\\aws.exe"));
  if (base::PathExists(installer_default)) {
    return installer_default;
  }
#endif
  return std::nullopt;
}

AwsCliRunner::AwsCliRunner(base::FilePath aws_exe)
    : aws_exe_(std::move(aws_exe)) {}

AwsCliRunner::~AwsCliRunner() = default;

std::unique_ptr<AwsCliRunner::Job> AwsCliRunner::Run(
    std::vector<std::string> args,
    Options options,
    OutputCallback on_output,
    DoneCallback on_done) {
  if (!IsAwsExecutable(aws_exe_)) {
    base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
        FROM_HERE, base::BindOnce(std::move(on_done), Result()));
    return nullptr;
  }
  auto job = base::WrapUnique(new Job());
  job->core_ =
      base::MakeRefCounted<Job::Core>(base::SequencedTaskRunner::GetCurrentDefault());
  job->on_output_ = std::move(on_output);
  job->on_done_ = std::move(on_done);
  job->max_output_bytes_ = options.max_output_bytes;
  job->result_.launched = true;

  base::WeakPtr<Job> weak = job->weak_factory_.GetWeakPtr();
  base::ThreadPool::PostTask(
      FROM_HERE,
      {base::MayBlock(), base::WithBaseSyncPrimitives(),
       base::TaskPriority::USER_VISIBLE,
       base::TaskShutdownBehavior::CONTINUE_ON_SHUTDOWN},
      base::BindOnce(
          &LaunchAndWait, aws_exe_, std::move(args), options.timeout,
          std::move(options.environment), job->core_, base::BindRepeating(&Job::OnOutput, weak),
          base::BindRepeating(&Job::OnStreamClosed, weak),
          base::BindOnce(
              [](base::WeakPtr<Job> job, bool launched, int exit_code,
                 bool timed_out) {
                if (!job) {
                  return;
                }
                if (!launched) {
                  job->result_.launched = false;
                }
                job->OnExited(exit_code, timed_out);
              },
              weak)));
  return job;
}

// static
int AwsCliRunner::launch_count_for_testing() {
  return g_launch_count.load();
}

}  // namespace bhahma::aws
