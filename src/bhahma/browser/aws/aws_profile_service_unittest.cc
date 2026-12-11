// Copyright 2026 The Bhahma Authors.
//
// CONT-T4: AwsProfileService loads lazily, reloads on change while observed,
// and reads only the config file.

#include "bhahma/browser/aws/aws_profile_service.h"

#include "base/files/file_util.h"
#include "base/files/scoped_temp_dir.h"
#include "base/run_loop.h"
#include "base/scoped_observation.h"
#include "base/test/task_environment.h"
#include "base/test/test_timeouts.h"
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

}  // namespace
}  // namespace bhahma::aws
