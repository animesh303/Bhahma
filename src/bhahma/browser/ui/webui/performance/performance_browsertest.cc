// Copyright 2026 The Bhahma Authors.
//
// LEAN-T6: bhahma://performance drives the lean catalog end to end, through
// the real page and its Mojo handler.

#include <string>

#include "base/strings/string_number_conversions.h"
#include "base/test/run_until.h"
#include "bhahma/browser/lean/lean_catalog.h"
#include "bhahma/browser/lean/lean_prefs.h"
#include "bhahma/browser/ui/webui/performance/performance_ui.h"
#include "chrome/browser/autocomplete/autocomplete_classifier_factory.h"
#include "chrome/browser/browser_process.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/test/base/chrome_test_utils.h"
#include "chrome/test/base/platform_browser_test.h"
#include "components/omnibox/browser/autocomplete_classifier.h"
#include "components/omnibox/browser/autocomplete_match.h"
#include "components/prefs/pref_service.h"
#include "content/public/browser/web_contents.h"
#include "content/public/test/browser_test.h"
#include "content/public/test/browser_test_utils.h"
#include "testing/gtest/include/gtest/gtest.h"
#include "url/gurl.h"

namespace bhahma {
namespace {

// Resolves with the number of rendered rows once the first render is done.
constexpr char kWaitForRows[] = R"(
  new Promise(resolve => {
    const poll = () => {
      const rows = document.querySelectorAll('li.item').length;
      rows ? resolve(rows) : setTimeout(poll, 10);
    };
    poll();
  }))";

std::string ClickSwitch(const std::string& id) {
  return "document.getElementById('switch-" + id + "').click();";
}

class PerformancePageBrowserTest : public PlatformBrowserTest {
 protected:
  content::WebContents* web_contents() {
    return chrome_test_utils::GetActiveWebContents(this);
  }

  void OpenPage() {
    ASSERT_TRUE(content::NavigateToURL(web_contents(), GURL(kPerformanceURL)));
  }

  bool Visible(const std::string& selector) {
    return content::EvalJs(web_contents(),
                           content::JsReplace(
                               "!document.querySelector($1).hidden", selector))
        .ExtractBool();
  }
};

// Every catalog item has a row, grouped by its Bhahma default.
IN_PROC_BROWSER_TEST_F(PerformancePageBrowserTest, ListsEveryCatalogItem) {
  OpenPage();
  const auto& catalog = lean::GetLeanCatalog();
  EXPECT_EQ(content::EvalJs(web_contents(), kWaitForRows),
            static_cast<int>(catalog.size()));
  for (const lean::LeanItem& item : catalog) {
    SCOPED_TRACE(item.id);
    std::string list = lean::IsOnByDefault(item) ? "saving" : "optional";
    EXPECT_EQ(content::EvalJs(web_contents(),
                              "!!document.querySelector('#" + list +
                                  " #switch-" + item.id + "')"),
              true);
    if (!item.choices.empty()) {
      EXPECT_EQ(content::EvalJs(web_contents(),
                                "document.getElementById('switch-" +
                                    std::string(item.id) + "').value"),
                base::NumberToString(item.default_value));
      continue;
    }
    EXPECT_EQ(content::EvalJs(web_contents(),
                              "document.getElementById('switch-" +
                                  std::string(item.id) + "').checked"),
              lean::IsOnByDefault(item));
  }
  EXPECT_FALSE(Visible("#restart-banner"));
}

// A pref item applies at once; switching it back restores the default.
IN_PROC_BROWSER_TEST_F(PerformancePageBrowserTest, PrefToggleWritesPref) {
  PrefService* prefs = chrome_test_utils::GetProfile(this)->GetPrefs();
  ASSERT_FALSE(prefs->GetBoolean("translate.enabled"));
  OpenPage();
  ASSERT_GT(content::EvalJs(web_contents(), kWaitForRows).ExtractInt(), 0);

  ASSERT_TRUE(content::ExecJs(web_contents(), ClickSwitch("translate")));
  ASSERT_TRUE(base::test::RunUntil(
      [&] { return prefs->GetBoolean("translate.enabled"); }));
  ASSERT_TRUE(base::test::RunUntil([&] { return Visible("[data-id='translate'] .changed"); }));
  EXPECT_FALSE(Visible("#restart-banner"));

  ASSERT_TRUE(content::ExecJs(web_contents(), ClickSwitch("translate")));
  ASSERT_TRUE(base::test::RunUntil([&] {
    return prefs->FindPreference("translate.enabled")->IsDefaultValue();
  }));
}

// An int pref writes the catalog's on and off values.
IN_PROC_BROWSER_TEST_F(PerformancePageBrowserTest, IntPrefUsesCatalogValues) {
  PrefService* local_state = g_browser_process->local_state();
  const lean::LeanItem* item = lean::FindLeanItem("memory_saver");
  ASSERT_TRUE(item);
  OpenPage();
  ASSERT_GT(content::EvalJs(web_contents(), kWaitForRows).ExtractInt(), 0);

  ASSERT_TRUE(content::ExecJs(web_contents(), ClickSwitch("memory_saver")));
  ASSERT_TRUE(base::test::RunUntil([&] {
    return local_state->GetInteger(item->pref_name) == item->off_value;
  }));
  ASSERT_TRUE(content::ExecJs(web_contents(), ClickSwitch("memory_saver")));
  ASSERT_TRUE(base::test::RunUntil([&] {
    return local_state->FindPreference(item->pref_name)->IsDefaultValue();
  }));
}

// LEAN-R1: the discard time is a drop-down; picking the default clears the
// pref again.
IN_PROC_BROWSER_TEST_F(PerformancePageBrowserTest, DiscardTimeChoice) {
  PrefService* local_state = g_browser_process->local_state();
  const lean::LeanItem* item = lean::FindLeanItem("discard_after");
  ASSERT_TRUE(item);
  OpenPage();
  ASSERT_GT(content::EvalJs(web_contents(), kWaitForRows).ExtractInt(), 0);
  EXPECT_EQ(content::EvalJs(web_contents(),
                            "document.getElementById('switch-discard_after')"
                            ".options.length"),
            static_cast<int>(item->choices.size()));

  constexpr char kPick[] = R"(
    const select = document.getElementById('switch-discard_after');
    select.value = $1;
    select.dispatchEvent(new Event('change'));)";
  ASSERT_TRUE(content::ExecJs(web_contents(), content::JsReplace(kPick, "10")));
  ASSERT_TRUE(base::test::RunUntil(
      [&] { return local_state->GetInteger(item->pref_name) == 10; }));
  ASSERT_TRUE(content::ExecJs(web_contents(), content::JsReplace(kPick, "30")));
  ASSERT_TRUE(base::test::RunUntil([&] {
    return local_state->FindPreference(item->pref_name)->IsDefaultValue();
  }));
}

// A feature item is stored for the next start and asks for a restart; the
// override read at startup picks the stored choice up.
IN_PROC_BROWSER_TEST_F(PerformancePageBrowserTest, FeatureToggleNeedsRestart) {
  PrefService* local_state = g_browser_process->local_state();
  const lean::LeanItem* item = lean::FindLeanItem("lens");
  ASSERT_TRUE(item);
  OpenPage();
  ASSERT_GT(content::EvalJs(web_contents(), kWaitForRows).ExtractInt(), 0);

  ASSERT_TRUE(content::ExecJs(web_contents(), ClickSwitch("lens")));
  ASSERT_TRUE(base::test::RunUntil([&] {
    return lean::GetFeatureChoice(*local_state, *item) == true;
  }));
  ASSERT_TRUE(base::test::RunUntil([&] { return Visible("#restart-banner"); }));
  EXPECT_TRUE(Visible("[data-id='lens'] .restart"));

  // Switching back clears the choice and the banner.
  ASSERT_TRUE(content::ExecJs(web_contents(), ClickSwitch("lens")));
  ASSERT_TRUE(base::test::RunUntil([&] {
    return !lean::GetFeatureChoice(*local_state, *item).has_value();
  }));
  ASSERT_TRUE(
      base::test::RunUntil([&] { return !Visible("#restart-banner"); }));
}

// Reset returns every changed item to the Bhahma default.
IN_PROC_BROWSER_TEST_F(PerformancePageBrowserTest, ResetAll) {
  PrefService* prefs = chrome_test_utils::GetProfile(this)->GetPrefs();
  PrefService* local_state = g_browser_process->local_state();
  prefs->SetBoolean("translate.enabled", true);
  lean::SetFeatureChoice(*local_state, *lean::FindLeanItem("lens"), true);
  OpenPage();
  ASSERT_GT(content::EvalJs(web_contents(), kWaitForRows).ExtractInt(), 0);

  ASSERT_TRUE(content::ExecJs(web_contents(),
                              "document.getElementById('reset').click();"));
  ASSERT_TRUE(base::test::RunUntil([&] {
    return prefs->FindPreference("translate.enabled")->IsDefaultValue() &&
           local_state->GetDict(lean::kFeatureChoicesPref).empty();
  }));
}

// Typing bhahma://performance in the omnibox goes to the page, not a search.
IN_PROC_BROWSER_TEST_F(PerformancePageBrowserTest, BhahmaSchemeAlias) {
  AutocompleteClassifier* classifier =
      AutocompleteClassifierFactory::GetForProfile(
          chrome_test_utils::GetProfile(this));
  for (const char16_t* typed :
       {u"bhahma://performance", u"bhahma:performance", u"Bhahma://Performance"}) {
    AutocompleteMatch match;
    classifier->Classify(typed, false, false,
                         metrics::OmniboxEventProto::INVALID_SPEC, &match,
                         nullptr);
    EXPECT_EQ(match.destination_url, GURL(kPerformanceURL)) << typed;
  }
}

}  // namespace
}  // namespace bhahma
