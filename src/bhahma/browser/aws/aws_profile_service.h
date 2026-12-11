// Copyright 2026 The Bhahma Authors.
//
// AwsProfileService (CONT-R2): the AWS CLI profiles of ~/.aws/config, or of
// the file named by AWS_CONFIG_FILE. It reads only that one file, never
// ~/.aws/credentials or the SSO caches (constraint C5), and only when asked:
// the first GetProfiles() or AddObserver() loads it. While it has observers it
// watches the file and reloads on change.
//
// The class takes the config path, so unit tests can point it at a temp file;
// AwsProfileServiceFactory makes the per-profile instance, and only while AWS
// mode is on.

#ifndef BHAHMA_BROWSER_AWS_AWS_PROFILE_SERVICE_H_
#define BHAHMA_BROWSER_AWS_AWS_PROFILE_SERVICE_H_

#include <memory>
#include <vector>

#include "base/files/file_path.h"
#include "base/memory/weak_ptr.h"
#include "base/observer_list.h"
#include "base/observer_list_types.h"
#include "base/sequence_checker.h"
#include "base/task/sequenced_task_runner.h"
#include "bhahma/components/aws/aws_config_parser.h"
#include "components/keyed_service/core/keyed_service.h"

namespace base {
class FilePathWatcher;
}

namespace bhahma::aws {

class AwsProfileService : public KeyedService {
 public:
  class Observer : public base::CheckedObserver {
   public:
    // The profile list changed (first load, or the file changed).
    virtual void OnAwsProfilesChanged() = 0;
  };

  // The config file the AWS CLI uses: AWS_CONFIG_FILE if set, else
  // <home>/.aws/config.
  static base::FilePath DefaultConfigPath();

  explicit AwsProfileService(base::FilePath config_path);
  AwsProfileService(const AwsProfileService&) = delete;
  AwsProfileService& operator=(const AwsProfileService&) = delete;
  ~AwsProfileService() override;

  // Starts the first load if it has not happened. Empty until it finishes.
  const std::vector<AwsProfile>& GetProfiles();
  const AwsProfile* FindProfile(std::string_view name);
  bool loaded() const { return loaded_; }
  // Parser warnings from the last load, and whether the file existed.
  const std::vector<std::string>& warnings() const { return config_.warnings; }
  bool file_found() const { return file_found_; }
  const base::FilePath& config_path() const { return config_path_; }

  // The first observer starts the load and the file watcher; the last one to
  // leave stops the watcher.
  void AddObserver(Observer* observer);
  void RemoveObserver(Observer* observer);

  // Reloads now (the palette's "Reload AWS profiles" command).
  void Reload();

  // KeyedService:
  void Shutdown() override;

 private:
  struct LoadResult;
  static LoadResult ReadAndParse(const base::FilePath& path);
  void OnLoaded(LoadResult result);
  void StartWatching();
  void StopWatching();
  void OnFileChanged(const base::FilePath& path, bool error);

  const base::FilePath config_path_;
  const scoped_refptr<base::SequencedTaskRunner> file_task_runner_;
  AwsConfig config_;
  bool loaded_ = false;
  bool loading_ = false;
  bool reload_pending_ = false;
  bool file_found_ = false;
  // Lives on file_task_runner_; created and destroyed there.
  std::unique_ptr<base::FilePathWatcher, base::OnTaskRunnerDeleter> watcher_;
  base::ObserverList<Observer> observers_;
  SEQUENCE_CHECKER(sequence_checker_);
  base::WeakPtrFactory<AwsProfileService> weak_factory_{this};
};

}  // namespace bhahma::aws

#endif  // BHAHMA_BROWSER_AWS_AWS_PROFILE_SERVICE_H_
