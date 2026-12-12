// Copyright 2026 The Bhahma Authors.

#include "bhahma/browser/aws/aws_profile_service.h"

#include <string>
#include <utility>

#include "base/environment.h"
#include "base/files/file_path_watcher.h"
#include "base/files/file_util.h"
#include "base/functional/bind.h"
#include "base/logging.h"
#include "base/path_service.h"
#include "base/strings/string_split.h"
#include "base/strings/string_util.h"
#include "base/task/sequenced_task_runner.h"
#include "base/task/bind_post_task.h"
#include "base/task/thread_pool.h"

namespace bhahma::aws {
namespace {

// Real config files are a few KB; this only stops a mistaken path from
// reading something huge.
constexpr size_t kMaxConfigSize = 1024 * 1024;
constexpr size_t kMaxProfileListSize = 256 * 1024;
constexpr base::TimeDelta kProfileListTimeout = base::Seconds(20);

}  // namespace

struct AwsProfileService::LoadResult {
  bool found = false;
  AwsConfig config;
  std::optional<FileStamp> credentials;  // Nullopt: no such file.
};

// static
base::FilePath AwsProfileService::DefaultConfigPath() {
  std::unique_ptr<base::Environment> env = base::Environment::Create();
  if (std::optional<std::string> from_env = env->GetVar("AWS_CONFIG_FILE");
      from_env && !from_env->empty()) {
    return base::FilePath::FromUTF8Unsafe(*from_env);
  }
  base::FilePath home;
  if (!base::PathService::Get(base::DIR_HOME, &home)) {
    return base::FilePath();
  }
  return home.AppendASCII(".aws").AppendASCII("config");
}

base::FilePath AwsProfileService::DefaultCredentialsPath() {
  std::unique_ptr<base::Environment> env = base::Environment::Create();
  if (std::optional<std::string> from_env =
          env->GetVar("AWS_SHARED_CREDENTIALS_FILE");
      from_env && !from_env->empty()) {
    return base::FilePath::FromUTF8Unsafe(*from_env);
  }
  if (std::optional<std::string> config = env->GetVar("AWS_CONFIG_FILE");
      config && !config->empty()) {
    return base::FilePath();
  }
  base::FilePath home;
  if (!base::PathService::Get(base::DIR_HOME, &home)) {
    return base::FilePath();
  }
  return home.AppendASCII(".aws").AppendASCII("credentials");
}

AwsProfileService::AwsProfileService(base::FilePath config_path,
                                     base::FilePath credentials_path)
    : config_path_(std::move(config_path)),
      credentials_path_(std::move(credentials_path)),
      file_task_runner_(base::ThreadPool::CreateSequencedTaskRunner(
          {base::MayBlock(), base::TaskPriority::USER_VISIBLE,
           base::TaskShutdownBehavior::SKIP_ON_SHUTDOWN})),
      watcher_(nullptr, base::OnTaskRunnerDeleter(file_task_runner_)) {}

AwsProfileService::~AwsProfileService() = default;

const std::vector<AwsProfile>& AwsProfileService::GetProfiles() {
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
  if (!loaded_ && !loading_) {
    Reload();
  }
  return config_.profiles;
}

const AwsProfile* AwsProfileService::FindProfile(std::string_view name) {
  GetProfiles();
  return config_.FindProfile(name);
}

void AwsProfileService::AddObserver(Observer* observer) {
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
  const bool first = observers_.empty();
  observers_.AddObserver(observer);
  if (first) {
    StartWatching();
    if (!loaded_ && !loading_) {
      Reload();
    }
  }
}

void AwsProfileService::RemoveObserver(Observer* observer) {
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
  observers_.RemoveObserver(observer);
  if (observers_.empty()) {
    StopWatching();
  }
}

void AwsProfileService::Reload() {
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
  if (config_path_.empty()) {
    loaded_ = true;
    return;
  }
  if (loading_) {
    // An editor saving the file can fire several changes; read once more
    // after the current read, not once per change.
    reload_pending_ = true;
    return;
  }
  loading_ = true;
  file_task_runner_->PostTaskAndReplyWithResult(
      FROM_HERE, base::BindOnce(&AwsProfileService::ReadAndParse, config_path_,
                                credentials_path_),
      base::BindOnce(&AwsProfileService::OnLoaded,
                     weak_factory_.GetWeakPtr()));
}

// static
AwsProfileService::LoadResult AwsProfileService::ReadAndParse(
    const base::FilePath& path,
    const base::FilePath& credentials_path) {
  LoadResult result;
  // Only the credentials file's size and time; never its contents.
  base::File::Info info;
  if (!credentials_path.empty() &&
      base::GetFileInfo(credentials_path, &info) && !info.is_directory) {
    result.credentials = FileStamp(info.size, info.last_modified);
  }
  std::string contents;
  if (!base::ReadFileToStringWithMaxSize(path, &contents, kMaxConfigSize)) {
    result.found = base::PathExists(path);
    if (result.found) {
      result.config.warnings.push_back(
          "The AWS config file could not be read, or is larger than 1 MB.");
    }
    return result;
  }
  result.found = true;
  result.config = ParseAwsConfig(contents);
  return result;
}

void AwsProfileService::OnLoaded(LoadResult result) {
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
  file_found_ = result.found;
  file_config_ = std::move(result.config);
  if (credentials_path_.empty() || result.credentials == listed_stamp_) {
    return FinishLoad();
  }
  if (!result.credentials) {
    // The credentials file is gone: so are the names only it had.
    cli_names_.clear();
    listed_stamp_.reset();
    return FinishLoad();
  }
  pending_stamp_ = result.credentials;
  base::ThreadPool::PostTaskAndReplyWithResult(
      FROM_HERE, {base::MayBlock(), base::TaskPriority::USER_VISIBLE},
      base::BindOnce(&AwsCliRunner::FindAwsExecutable),
      base::BindOnce(&AwsProfileService::OnFoundCli,
                     weak_factory_.GetWeakPtr()));
}

void AwsProfileService::OnFoundCli(std::optional<base::FilePath> aws_exe) {
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
  if (!aws_exe) {
    // No CLI, so no names; tried again on the next load.
    cli_names_.clear();
    return FinishLoad();
  }
  runner_ = std::make_unique<AwsCliRunner>(*aws_exe);
  list_output_.clear();
  AwsCliRunner::Options options;
  options.timeout = kProfileListTimeout;
  options.max_output_bytes = kMaxProfileListSize;
  // The CLI lists from the same files Bhahma uses.
  options.environment[L"AWS_CONFIG_FILE"] = config_path_.value();
  options.environment[L"AWS_SHARED_CREDENTIALS_FILE"] =
      credentials_path_.value();
  list_job_ = runner_->Run(
      {"configure", "list-profiles"}, options,
      base::BindRepeating(&AwsProfileService::OnCliOutput,
                          weak_factory_.GetWeakPtr()),
      base::BindOnce(&AwsProfileService::OnCliListed,
                     weak_factory_.GetWeakPtr()));
}

void AwsProfileService::OnCliOutput(AwsCliRunner::Stream stream,
                                    std::string chunk) {
  if (stream == AwsCliRunner::Stream::kStdout) {
    list_output_ += chunk;
  }
}

void AwsProfileService::OnCliListed(AwsCliRunner::Result result) {
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
  // Not destroyed inside its own callback.
  if (list_job_) {
    base::SequencedTaskRunner::GetCurrentDefault()->DeleteSoon(
        FROM_HERE, std::move(list_job_));
  }
  if (result.launched && !result.timed_out && !result.truncated &&
      result.exit_code == 0) {
    cli_names_.clear();
    for (std::string_view line : base::SplitStringPiece(
             list_output_, "\r\n", base::TRIM_WHITESPACE,
             base::SPLIT_WANT_NONEMPTY)) {
      cli_names_.emplace_back(line);
    }
    listed_stamp_ = pending_stamp_;
  }
  // On failure the last names stay and the next load lists again.
  list_output_.clear();
  FinishLoad();
}

void AwsProfileService::FinishLoad() {
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
  config_ = file_config_;
  for (const std::string& name : cli_names_) {
    if (!config_.FindProfile(name)) {
      AwsProfile profile;
      profile.name = name;
      config_.profiles.push_back(std::move(profile));
    }
  }
  loading_ = false;
  loaded_ = true;
  for (Observer& observer : observers_) {
    observer.OnAwsProfilesChanged();
  }
  if (reload_pending_) {
    reload_pending_ = false;
    Reload();
  }
}

void AwsProfileService::StartWatching() {
  if (watcher_ || config_path_.empty()) {
    return;
  }
  watcher_.reset(new base::FilePathWatcher());
  // The watcher is used and deleted only on file_task_runner_, so the raw
  // pointer stays valid for the posted Watch().
  file_task_runner_->PostTask(
      FROM_HERE,
      base::BindOnce(
          [](base::FilePathWatcher* watcher, const base::FilePath& path,
             base::FilePathWatcher::Callback callback) {
            if (!watcher->Watch(path, base::FilePathWatcher::Type::kNonRecursive,
                                callback)) {
              LOG(WARNING) << "Bhahma: cannot watch the AWS config file";
            }
          },
          watcher_.get(), config_path_,
          base::BindPostTaskToCurrentDefault(
              base::BindRepeating(&AwsProfileService::OnFileChanged,
                                  weak_factory_.GetWeakPtr()))));
}

void AwsProfileService::StopWatching() {
  watcher_.reset();
}

void AwsProfileService::OnFileChanged(const base::FilePath& path, bool error) {
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
  if (!error && !observers_.empty()) {
    Reload();
  }
}

void AwsProfileService::Shutdown() {
  list_job_.reset();
  StopWatching();
  observers_.Clear();
}

}  // namespace bhahma::aws
