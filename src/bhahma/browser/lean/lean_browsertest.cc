// Copyright 2026 The Bhahma Authors.
//
// Browser tests for the lean defaults: LeanPrefs* (LEAN-T2), LeanFeatures*
// (LEAN-T3) and LeanKeepOn* (LEAN-T4). They run against a fresh profile, so
// every pref still has its default value.

#include "base/command_line.h"
#include "base/feature_list.h"
#include "base/test/run_until.h"
#include "base/time/time.h"
#include "base/values.h"
#include "bhahma/browser/lean/lean_catalog.h"
#include "bhahma/browser/lean/lean_features.h"
#include "bhahma/browser/lean/lean_prefs.h"
#include "chrome/browser/performance_manager/policies/memory_saver_mode_policy.h"
#include "chrome/browser/browser_process.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/test/base/chrome_test_utils.h"
#include "chrome/test/base/platform_browser_test.h"
#include "components/prefs/pref_service.h"
#include "content/public/browser/site_isolation_policy.h"
#include "content/public/test/browser_test.h"
#include "testing/gtest/include/gtest/gtest.h"
#include "third_party/blink/public/common/features.h"

namespace bhahma::lean {
namespace {

PrefService* PrefsFor(Scope scope, const PlatformBrowserTest* test) {
  return scope == Scope::kLocalState
             ? g_browser_process->local_state()
             : chrome_test_utils::GetProfile(test)->GetPrefs();
}

using LeanPrefsBrowserTest = PlatformBrowserTest;

// Every catalog pref is registered, has the expected type, and defaults to the
// Bhahma value. A failure here usually means an upstream pref was renamed or
// moved between local state and profile prefs.
IN_PROC_BROWSER_TEST_F(LeanPrefsBrowserTest, CatalogDefaultsApplied) {
  int checked = 0;
  for (const LeanItem& item : GetLeanCatalog()) {
    if (item.kind != Kind::kPref) {
      continue;
    }
    SCOPED_TRACE(item.id);
    PrefService* prefs = PrefsFor(item.scope, this);
    const PrefService::Preference* pref = prefs->FindPreference(item.pref_name);
    ASSERT_TRUE(pref) << item.pref_name << " is not registered";
    EXPECT_TRUE(pref->IsDefaultValue()) << item.pref_name;
    base::Value expected = item.value_type == ValueType::kBool
                               ? base::Value(item.default_value != 0)
                               : base::Value(item.default_value);
    EXPECT_EQ(*pref->GetValue(), expected) << item.pref_name;
    ++checked;
  }
  EXPECT_GT(checked, 0);
}

// COMPAT-R5: the effective sign-in pref, which Chromium derives at startup from
// the catalog's signin.allowed_on_next_startup, ends up false.
IN_PROC_BROWSER_TEST_F(LeanPrefsBrowserTest, BrowserSigninDisallowed) {
  EXPECT_FALSE(
      chrome_test_utils::GetProfile(this)->GetPrefs()->GetBoolean(
          "signin.allowed"));
}

using LeanFeaturesBrowserTest = PlatformBrowserTest;

IN_PROC_BROWSER_TEST_F(LeanFeaturesBrowserTest, CatalogOverridesApplied) {
  int checked = 0;
  for (const LeanItem& item : GetLeanCatalog()) {
    if (item.kind != Kind::kFeature) {
      continue;
    }
    SCOPED_TRACE(item.id);
    EXPECT_EQ(base::FeatureList::IsEnabled(*item.feature), item.feature_enabled)
        << item.feature->name;
    ++checked;
  }
  EXPECT_GT(checked, 0);
}

using LeanKeepOnBrowserTest = PlatformBrowserTest;

// LEAN-R2 and LEAN-R8: resource-saving and security features Bhahma keeps on.
IN_PROC_BROWSER_TEST_F(LeanKeepOnBrowserTest, ResourceSaversStayOn) {
  EXPECT_TRUE(
      base::FeatureList::IsEnabled(blink::features::kIntensiveWakeUpThrottling));

  PrefService* local_state = g_browser_process->local_state();
  EXPECT_TRUE(local_state->GetBoolean("hardware_acceleration_mode.enabled"));
  EXPECT_TRUE(local_state->GetBoolean("performance_tuning.tab_freezing.enabled"));
  // BatterySaverModeState::kDisabled is 0; upstream defaults to "below
  // threshold" and Bhahma leaves it alone.
  EXPECT_NE(local_state->GetInteger("performance_tuning.battery_saver_mode.state"),
            0);
}

IN_PROC_BROWSER_TEST_F(LeanKeepOnBrowserTest, FullSiteIsolationStaysOn) {
  EXPECT_TRUE(content::SiteIsolationPolicy::UseDedicatedProcessesForAllSites());
}

// LEAN-T9: --bhahma-upstream-defaults starts with Chromium's own defaults, so
// one binary can be benchmarked both ways.
class LeanUpstreamDefaultsBrowserTest : public PlatformBrowserTest {
 protected:
  void SetUpCommandLine(base::CommandLine* command_line) override {
    PlatformBrowserTest::SetUpCommandLine(command_line);
    command_line->AppendSwitch(kUpstreamDefaultsSwitch);
  }
};

IN_PROC_BROWSER_TEST_F(LeanUpstreamDefaultsBrowserTest, NoLeanOverrides) {
  EXPECT_TRUE(UseUpstreamDefaults());
  EXPECT_TRUE(GetFeatureOverrides(g_browser_process->local_state()).empty());

  // Upstream values for a few catalog prefs: Memory Saver off, medium
  // aggressiveness, translate offered.
  PrefService* local_state = g_browser_process->local_state();
  EXPECT_EQ(local_state->GetInteger(
                "performance_tuning.high_efficiency_mode.state"),
            0);
  EXPECT_EQ(local_state->GetInteger(
                "performance_tuning.high_efficiency_mode.aggressiveness"),
            1);
  EXPECT_TRUE(chrome_test_utils::GetProfile(this)->GetPrefs()->GetBoolean(
      "translate.enabled"));
}

using LeanDiscardTimeBrowserTest = PlatformBrowserTest;

// LEAN-R1: aggressive Memory Saver (Bhahma's default) discards after the
// user-chosen time, 30 minutes unless changed, and a change applies at once.
IN_PROC_BROWSER_TEST_F(LeanDiscardTimeBrowserTest, PolicyUsesPref) {
  auto* policy =
      performance_manager::policies::MemorySaverModePolicy::GetInstance();
  ASSERT_TRUE(policy);
  ASSERT_TRUE(base::test::RunUntil([&] {
    return policy->GetTimeBeforeDiscardForTesting() == base::Minutes(30);
  }));

  g_browser_process->local_state()->SetInteger(kDiscardAfterMinutesPref, 10);
  EXPECT_EQ(GetAggressiveDiscardTime(), base::Minutes(10));
  EXPECT_EQ(policy->GetTimeBeforeDiscardForTesting(), base::Minutes(10));

  // A value outside the choices falls back to the default.
  g_browser_process->local_state()->SetInteger(kDiscardAfterMinutesPref, 7);
  EXPECT_EQ(GetAggressiveDiscardTime(), base::Minutes(30));
}

// LEAN-R1: a time saved in an earlier session is the one used from startup,
// not only after a change (the PRE_ step saves it; local state persists into
// the main step's browser).
IN_PROC_BROWSER_TEST_F(LeanDiscardTimeBrowserTest,
                       PRE_SavedValueAppliesAtStartup) {
  g_browser_process->local_state()->SetInteger(kDiscardAfterMinutesPref, 60);
}

IN_PROC_BROWSER_TEST_F(LeanDiscardTimeBrowserTest,
                       SavedValueAppliesAtStartup) {
  EXPECT_EQ(g_browser_process->local_state()->GetInteger(
                kDiscardAfterMinutesPref),
            60);
  auto* policy =
      performance_manager::policies::MemorySaverModePolicy::GetInstance();
  ASSERT_TRUE(policy);
  EXPECT_TRUE(base::test::RunUntil([&] {
    return policy->GetTimeBeforeDiscardForTesting() == base::Minutes(60);
  }));
}

}  // namespace
}  // namespace bhahma::lean
