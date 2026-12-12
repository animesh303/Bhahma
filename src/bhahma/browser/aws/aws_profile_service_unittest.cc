// Copyright 2026 The Bhahma Authors.
//
// CONT-T4: AwsProfileService loads lazily, reloads on change while observed,
// and reads only the config file.

#include "bhahma/browser/aws/aws_profile_service.h"

#include "base/environment.h"
#include "base/files/file_util.h"
#include "base/files/scoped_temp_dir.h"
#include "base/path_service.h"
#include "base/run_loop.h"
#include "base/scoped_observation.h"
#include "base/test/task_environment.h"
#include "base/test/test_timeouts.h"
#include "bhahma/browser/aws/aws_cli_runner.h"
#include "build/build_config.h"
#include "testing/gtest/include/gtest/gtest.h"

namespace bhahma::aws {
namespace {

constexpr char kConfig1[] =
    "[default]\nregion = us-east-1\n\n"
    "[profile prod]\nrole_arn = arn:aws:iam::111122223333:role/Admin\n"
    "source_profile = default\nregion = eu-west-1\nbhahma_env = prod\n";
constexpr char kConfig2[] =
    "[default]\nregion = us-east-1\n\n"
    "[profile dev]\nsso_session = corp\nsso_account_id = 444455556666\n"
    "sso_role_name = Dev\n\n"
    "[sso-session corp]\nsso_start_url = https://corp.awsapps.com/start\n"
    "sso_region = us-east-1\n";

class ChangeWaiter : public AwsProfileService::Observer {
 public:
  explicit ChangeWaiter(AwsProfileService* service) {
    observation_.Observe(service);
  }
  void OnAwsProfilesChanged() override {
    ++changes_;
    if (loop_) {
      loop_->Quit();
    }
  }
  void Wait() {
    base::RunLoop loop;
    loop_ = &loop;
    loop.Run();
    loop_ = nullptr;
  }
  int changes() const { return changes_; }

 private:
  int changes_ = 0;
  raw_ptr<base::RunLoop> loop_ = nullptr;
  base::ScopedObservation<AwsProfileService, AwsProfileService::Observer>
      observation_{this};
};

class AwsProfileServiceTest : public testing::Test {
 protected:
  void SetUp() override {
    ASSERT_TRUE(dir_.CreateUniqueTempDir());
    config_ = dir_.GetPath().AppendASCII("config");
  }

  base::test::TaskEnvironment task_environment_{
      base::test::TaskEnvironment::MainThreadType::IO};
  base::ScopedTempDir dir_;
  base::FilePath config_;
};

TEST_F(AwsProfileServiceTest, LoadsLazily) {
  ASSERT_TRUE(base::WriteFile(config_, kConfig1));
  AwsProfileService service(config_);
  task_environment_.RunUntilIdle();
  // Nothing read until asked.
  EXPECT_FALSE(service.loaded());

  EXPECT_TRUE(service.GetProfiles().empty());  // Starts the load.
  task_environment_.RunUntilIdle();
  ASSERT_TRUE(service.loaded());
  EXPECT_TRUE(service.file_found());
  ASSERT_EQ(service.GetProfiles().size(), 2u);
  const AwsProfile* prod = service.FindProfile("prod");
  ASSERT_TRUE(prod);
  EXPECT_EQ(prod->account_id, "111122223333");
  EXPECT_EQ(prod->region, "eu-west-1");
  EXPECT_EQ(prod->env_hint, "prod");
}

TEST_F(AwsProfileServiceTest, MissingFile) {
  AwsProfileService service(config_);
  service.GetProfiles();
  task_environment_.RunUntilIdle();
  EXPECT_TRUE(service.loaded());
  EXPECT_FALSE(service.file_found());
  EXPECT_TRUE(service.GetProfiles().empty());
}

TEST_F(AwsProfileServiceTest, ReloadsOnChangeWhileObserved) {
  ASSERT_TRUE(base::WriteFile(config_, kConfig1));
  AwsProfileService service(config_);
  ChangeWaiter waiter(&service);
  waiter.Wait();  // First load, started by the observer.
  ASSERT_EQ(service.GetProfiles().size(), 2u);
  EXPECT_TRUE(service.FindProfile("prod"));

  // The watcher must be armed before the change.
  task_environment_.RunUntilIdle();
  ASSERT_TRUE(base::WriteFile(config_, kConfig2));
  while (!service.FindProfile("dev")) {
    waiter.Wait();
  }
  EXPECT_FALSE(service.FindProfile("prod"));
  const AwsProfile* dev = service.FindProfile("dev");
  EXPECT_EQ(dev->account_id, "444455556666");
  EXPECT_EQ(dev->sso_start_url, "https://corp.awsapps.com/start");
}

TEST_F(AwsProfileServiceTest, ReloadOnRequest) {
  ASSERT_TRUE(base::WriteFile(config_, kConfig1));
  AwsProfileService service(config_);
  service.GetProfiles();
  task_environment_.RunUntilIdle();
  ASSERT_TRUE(base::WriteFile(config_, kConfig2));
  // Not observed: no watcher, so no reload until asked.
  task_environment_.RunUntilIdle();
  EXPECT_TRUE(service.FindProfile("prod"));
  service.Reload();
  task_environment_.RunUntilIdle();
  EXPECT_TRUE(service.FindProfile("dev"));
}

// CONT-R2 AC5/AC6: profiles only in the credentials file come from
// `aws configure list-profiles` (the fake CLI here); the file itself is never
// read, and the CLI runs again only when the file changes.
TEST_F(AwsProfileServiceTest, ListsCredentialsFileProfilesFromCli) {
#if !BUILDFLAG(IS_WIN)
  GTEST_SKIP() << "The runner is Windows-only for now.";
#else
  base::FilePath exe_dir;
  ASSERT_TRUE(base::PathService::Get(base::DIR_EXE, &exe_dir));
  ASSERT_TRUE(base::PathExists(exe_dir.AppendASCII("fake_aws")));
  std::unique_ptr<base::Environment> env = base::Environment::Create();
  const std::string old_path = env->GetVar("PATH").value_or("");
  env->SetVar("PATH", exe_dir.AppendASCII("fake_aws").AsUTF8Unsafe() + ";" +
                          exe_dir.AsUTF8Unsafe() + ";" + old_path);
  env->SetVar("FAKE_AWS_PROFILES", "default,prod,from_creds");

  const base::FilePath credentials = dir_.GetPath().AppendASCII("credentials");
  ASSERT_TRUE(base::WriteFile(config_, kConfig1));
  ASSERT_TRUE(base::WriteFile(credentials, "placeholder"));
  AwsProfileService service(config_, credentials);
  ChangeWaiter waiter(&service);
  waiter.Wait();
  ASSERT_EQ(service.GetProfiles().size(), 3u);
  const AwsProfile* from_creds = service.FindProfile("from_creds");
  ASSERT_TRUE(from_creds);
  EXPECT_EQ(from_creds->type, AwsProfileType::kOther);
  // The config file's details win for names in both.
  EXPECT_EQ(service.FindProfile("prod")->account_id, "111122223333");

  // Credentials unchanged: no new CLI run.
  const int launches = AwsCliRunner::launch_count_for_testing();
  service.Reload();
  waiter.Wait();
  EXPECT_EQ(AwsCliRunner::launch_count_for_testing(), launches);
  EXPECT_TRUE(service.FindProfile("from_creds"));

  // Changed: listed again.
  env->SetVar("FAKE_AWS_PROFILES", "default,prod,added_later");
  ASSERT_TRUE(base::WriteFile(credentials, "placeholder, now longer"));
  service.Reload();
  while (!service.FindProfile("added_later")) {
    waiter.Wait();
  }
  EXPECT_FALSE(service.FindProfile("from_creds"));

  // Removed: its names go too.
  ASSERT_TRUE(base::DeleteFile(credentials));
  service.Reload();
  waiter.Wait();
  EXPECT_FALSE(service.FindProfile("added_later"));
  EXPECT_EQ(service.GetProfiles().size(), 2u);

  env->SetVar("PATH", old_path);
  env->UnSetVar("FAKE_AWS_PROFILES");
#endif
}

}  // namespace
}  // namespace bhahma::aws
