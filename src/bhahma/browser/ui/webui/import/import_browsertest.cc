// Copyright 2026 The Bhahma Authors.
//
// COMPAT-T5: bhahma://import against the fixture Chrome profile
// (//bhahma/browser/importer/test). No real Chrome profile is read.

#include <string>

#include <algorithm>
#include "base/files/file_util.h"
#include "base/files/scoped_temp_dir.h"
#include "base/test/run_until.h"
#include "base/threading/thread_restrictions.h"
#include "bhahma/browser/importer/chrome_profile_import.h"
#include "bhahma/browser/importer/chrome_profile_reader.h"
#include "bhahma/browser/importer/test/chrome_profile_fixture.h"
#include "bhahma/components/url/bhahma_scheme.h"
#include "chrome/browser/bookmarks/bookmark_model_factory.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/search_engines/template_url_service_factory.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/test/base/in_process_browser_test.h"
#include "chrome/test/base/search_test_utils.h"
#include "chrome/test/base/ui_test_utils.h"
#include "components/bookmarks/browser/bookmark_model.h"
#include "components/bookmarks/browser/bookmark_node.h"
#include "components/bookmarks/test/bookmark_test_helpers.h"
#include "components/search_engines/template_url_service.h"
#include "content/public/browser/web_contents.h"
#include "content/public/test/browser_test.h"
#include "content/public/test/browser_test_utils.h"
#include "testing/gtest/include/gtest/gtest.h"
#include "url/gurl.h"

namespace bhahma::import_page {
namespace {

size_t CountUrls(const bookmarks::BookmarkNode* node) {
  size_t count = node->is_url() ? 1 : 0;
  for (const auto& child : node->children()) {
    count += CountUrls(child.get());
  }
  return count;
}

class ChromeImportBrowserTest : public InProcessBrowserTest {
 protected:
  virtual bool WithFixture() const { return true; }

  void SetUpOnMainThread() override {
    InProcessBrowserTest::SetUpOnMainThread();
    base::ScopedAllowBlockingForTesting allow;
    ASSERT_TRUE(dir_.CreateUniqueTempDir());
    if (WithFixture()) {
      ASSERT_TRUE(importer::test::WriteChromeFixture(dir_.GetPath()));
    }
    importer::SetChromeUserDataDirForTesting(dir_.GetPath());
  }
  void TearDownOnMainThread() override {
    importer::SetChromeUserDataDirForTesting(base::FilePath());
    InProcessBrowserTest::TearDownOnMainThread();
  }

  content::WebContents* web_contents() {
    return browser()->GetTabStripModel()->GetActiveWebContents();
  }
  void OpenPage() {
    ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(), GURL(kImportURL)));
    ASSERT_TRUE(base::test::RunUntil([&] {
      return content::EvalJs(web_contents(),
                             "document.body.dataset.ready === 'true'")
          .ExtractBool();
    }));
  }
  std::string Js(const std::string& script) {
    return content::EvalJs(web_contents(), script).ExtractString();
  }

  base::ScopedTempDir dir_;
};

IN_PROC_BROWSER_TEST_F(ChromeImportBrowserTest, ImportsBookmarksHistoryEngines) {
  Profile* profile = browser()->GetProfile();
  bookmarks::BookmarkModel* model =
      BookmarkModelFactory::GetForBrowserContext(profile);
  bookmarks::test::WaitForBookmarkModelToLoad(model);
  TemplateURLService* engines =
      TemplateURLServiceFactory::GetForProfile(profile);
  search_test_utils::WaitForTemplateURLServiceToLoad(engines);

  OpenPage();
  EXPECT_EQ(Js("[...document.querySelectorAll('#source option')]"
               ".map(o => o.textContent).join(',')"),
            "Work,Home");
  ASSERT_TRUE(content::ExecJs(web_contents(),
                              "document.getElementById('import').click()"));
  ASSERT_TRUE(base::test::RunUntil([&] {
    return content::EvalJs(web_contents(),
                           "document.body.dataset.done === 'true'")
        .ExtractBool();
  }));
  EXPECT_EQ(Js("document.getElementById('status').textContent"),
            "Imported: 3 bookmarks, 2 history entries, 1 search engines.");
  EXPECT_EQ(content::EvalJs(web_contents(),
                            "document.querySelectorAll('#errors li').length")
                .ExtractInt(),
            0);

  // COMPAT-R6 AC1: the counts match the source.
  const bookmarks::BookmarkNode* other = model->other_node();
  ASSERT_FALSE(other->children().empty());
  const bookmarks::BookmarkNode* folder = other->children().back().get();
  EXPECT_EQ(folder->GetTitle(), importer::kImportFolderTitle);
  EXPECT_EQ(CountUrls(folder), 3u);
  ASSERT_EQ(folder->children().size(), 2u);  // Bar and Other; Mobile empty.
  EXPECT_EQ(folder->children()[0]->GetTitle(), u"Bookmarks bar");

  ui_test_utils::HistoryEnumerator history(profile);
  const std::vector<GURL>& urls = history.urls();
  EXPECT_TRUE(std::ranges::contains(urls, GURL("https://a.example/")));
  EXPECT_TRUE(std::ranges::contains(urls, GURL("http://b.example/")));
  EXPECT_FALSE(std::ranges::contains(urls, GURL("https://hidden.example/")));

  EXPECT_TRUE(engines->GetTemplateURLForKeyword(u"docs"));
}

IN_PROC_BROWSER_TEST_F(ChromeImportBrowserTest, ListsExtensionsForWebStore) {
  OpenPage();
  EXPECT_EQ(Js("document.getElementById('extensions').dataset.count"), "2");
  EXPECT_EQ(Js("document.querySelector('#extensions li span').textContent"),
            "Dark Reader");
  EXPECT_EQ(Js("document.querySelector('#extensions li a').href"),
            std::string("https://chromewebstore.google.com/detail/") +
                importer::test::kDarkReaderId);
  // The other profile has none.
  ASSERT_TRUE(content::ExecJs(
      web_contents(),
      "const s = document.getElementById('source'); s.value = '1';"
      "s.dispatchEvent(new Event('change'));"));
  ASSERT_TRUE(base::test::RunUntil([&] {
    return Js("document.getElementById('extensions').dataset.count") == "0";
  }));
}

IN_PROC_BROWSER_TEST_F(ChromeImportBrowserTest, ExplainsPasswordCsv) {
  OpenPage();
  // COMPAT-R6 AC2.
  const std::string text =
      Js("document.getElementById('passwords-text').textContent");
  EXPECT_NE(text.find("Export passwords"), std::string::npos);
  EXPECT_NE(text.find("CSV"), std::string::npos);
  ASSERT_TRUE(content::ExecJs(web_contents(),
                              "document.getElementById('passwords').click()"));
  ASSERT_TRUE(base::test::RunUntil([&] {
    return web_contents()->GetVisibleURL().host() == "password-manager";
  }));
}

IN_PROC_BROWSER_TEST_F(ChromeImportBrowserTest, RejectsUnknownSource) {
  OpenPage();
  EXPECT_EQ(content::EvalJs(web_contents(),
                            "(async () => {"
                            "  const {PageHandler} = await import("
                            "      './import.mojom-webui.js');"
                            "  const {result} = await PageHandler.getRemote()"
                            "      .import('../../Windows', true, true, true);"
                            "  return result.errors.length;"
                            "})()")
                .ExtractInt(),
            1);
}

class ChromeImportNoChromeBrowserTest : public ChromeImportBrowserTest {
 protected:
  bool WithFixture() const override { return false; }
};

IN_PROC_BROWSER_TEST_F(ChromeImportNoChromeBrowserTest, SaysNoneFound) {
  OpenPage();
  EXPECT_FALSE(content::EvalJs(web_contents(),
                               "document.getElementById('no-chrome').hidden")
                   .ExtractBool());
  EXPECT_TRUE(content::EvalJs(web_contents(),
                              "document.getElementById('form').hidden")
                  .ExtractBool());
}

}  // namespace
}  // namespace bhahma::import_page
