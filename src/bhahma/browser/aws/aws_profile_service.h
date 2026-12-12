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
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "base/files/file_path.h"
#include "base/memory/weak_ptr.h"
#include "base/observer_list.h"
#include "base/observer_list_types.h"
#include "base/sequence_checker.h"
#include "base/time/time.h"
#include "base/task/sequenced_task_runner.h"
#include "bhahma/browser/aws/aws_cli_runner.h"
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

  // The shared credentials file to list profile names from, or empty for
  // none: AWS_SHARED_CREDENTIALS_FILE if set, else <home>/.aws/credentials,
  // but empty when AWS_CONFIG_FILE points elsewhere without it (a custom or
  // test setup must not pick up the real file).
  static base::FilePath DefaultCredentialsPath();

  // `credentials_path` (may be empty): Bhahma never opens this file. When its
  // size or time changes, `aws configure list-profiles` lists every profile
  // name the AWS CLI knows, and names the config file lacks are added as
  // profiles of type kOther (CONT-R2 AC5). Console sign-in still gets their
  // credentials from the CLI, on demand.
  explicit AwsProfileService(base::FilePath config_path,
                             base::FilePath credentials_path = {});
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

  // Re-reads the config file now, and re-lists names from the CLI if the
  // credentials file changed. The palette and bhahma://settings/aws call it
  // when they open, so profiles added while Bhahma runs show up (CONT-R2
  // AC6); it is cheap when nothing changed.
  void Reload();

  // KeyedService:
  void Shutdown() override;

 private:
  struct LoadResult;
  // Size and last-modified time of the credentials file.
  using FileStamp = std::pair<int64_t, base::Time>;
  static LoadResult ReadAndParse(const base::FilePath& path,
                                 const base::FilePath& credentials_path);
  void OnLoaded(LoadResult result);
  void OnFoundCli(std::optional<base::FilePath> aws_exe);
  void OnCliOutput(AwsCliRunner::Stream stream, std::string chunk);
  void OnCliListed(AwsCliRunner::Result result);
  // Publishes the parsed file plus the CLI's extra names.
  void FinishLoad();
  void StartWatching();
  void StopWatching();
  void OnFileChanged(const base::FilePath& path, bool error);

  const base::FilePath config_path_;
  const base::FilePath credentials_path_;
  const scoped_refptr<base::SequencedTaskRunner> file_task_runner_;
  AwsConfig config_;
  AwsConfig file_config_;  // The last parse, before the CLI's names.
  std::vector<std::string> cli_names_;
  std::optional<FileStamp> listed_stamp_;   // Credentials file last listed.
  std::optional<FileStamp> pending_stamp_;  // Being listed now.
  std::unique_ptr<AwsCliRunner> runner_;
  std::unique_ptr<AwsCliRunner::Job> list_job_;
  std::string list_output_;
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
