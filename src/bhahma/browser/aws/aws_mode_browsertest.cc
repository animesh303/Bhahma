// Copyright 2026 The Bhahma Authors.
//
// CONT-T2: AWS mode is off by default, and while it is off nothing AWS-related
// exists: no profile service, no ~/.aws read, no `aws` process. Later AWS
// tasks add their own "nothing registered" checks here.

#include "base/run_loop.h"
#include "bhahma/browser/aws/aws_cli_runner.h"
#include "bhahma/browser/aws/aws_mode.h"
#include "bhahma/browser/aws/aws_profile_service.h"
#include "bhahma/browser/aws/aws_profile_service_factory.h"
#include "bhahma/browser/lean/lean_catalog.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/test/base/in_process_browser_test.h"
#include "components/prefs/pref_service.h"
#include "content/public/test/browser_test.h"
#include "testing/gtest/include/gtest/gtest.h"

namespace bhahma::aws {
namespace {

using AwsModeOffBrowserTest = InProcessBrowserTest;

IN_PROC_BROWSER_TEST_F(AwsModeOffBrowserTest, NothingRegistered) {
  Profile* profile = browser()->GetProfile();
  EXPECT_FALSE(IsAwsModeEnabled(*profile->GetPrefs()));
  EXPECT_FALSE(AwsProfileServiceFactory::GetForProfile(profile));
  EXPECT_FALSE(AwsProfileServiceFactory::HasServiceForTesting(profile));
  EXPECT_EQ(AwsCliRunner::launch_count_for_testing(), 0);
}

// The switch is on bhahma://performance.
IN_PROC_BROWSER_TEST_F(AwsModeOffBrowserTest, ListedOnPerformancePage) {
  const lean::LeanItem* item = lean::FindLeanItem("aws_mode");
  ASSERT_TRUE(item);
  EXPECT_STREQ(item->pref_name, kAwsModeEnabledPref);
}

IN_PROC_BROWSER_TEST_F(AwsModeOffBrowserTest, TurningOnCreatesService) {
  Profile* profile = browser()->GetProfile();
  profile->GetPrefs()->SetBoolean(kAwsModeEnabledPref, true);
  AwsProfileService* service = AwsProfileServiceFactory::GetForProfile(profile);
  ASSERT_TRUE(service);
  EXPECT_EQ(service->config_path(), AwsProfileService::DefaultConfigPath());
  // Created, but nothing read until something asks for profiles.
  EXPECT_FALSE(service->loaded());
  EXPECT_EQ(AwsCliRunner::launch_count_for_testing(), 0);
  // Incognito shares it.
  EXPECT_EQ(AwsProfileServiceFactory::GetForProfile(
                profile->GetPrimaryOTRProfile(/*create_if_needed=*/true)),
            service);
}

}  // namespace
}  // namespace bhahma::aws
