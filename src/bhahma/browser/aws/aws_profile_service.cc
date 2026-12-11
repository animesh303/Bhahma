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
#include "base/task/bind_post_task.h"
#include "base/task/thread_pool.h"

namespace bhahma::aws {
namespace {

// Real config files are a few KB; this only stops a mistaken path from
// reading something huge.
constexpr size_t kMaxConfigSize = 1024 * 1024;

}  // namespace

struct AwsProfileService::LoadResult {
  bool found = false;
  AwsConfig config;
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

AwsProfileService::AwsProfileService(base::FilePath config_path)
    : config_path_(std::move(config_path)),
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
      FROM_HERE, base::BindOnce(&AwsProfileService::ReadAndParse, config_path_),
      base::BindOnce(&AwsProfileService::OnLoaded,
                     weak_factory_.GetWeakPtr()));
}

// static
AwsProfileService::LoadResult AwsProfileService::ReadAndParse(
    const base::FilePath& path) {
  LoadResult result;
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
  loading_ = false;
  loaded_ = true;
  file_found_ = result.found;
  config_ = std::move(result.config);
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
  StopWatching();
  observers_.Clear();
}

}  // namespace bhahma::aws
