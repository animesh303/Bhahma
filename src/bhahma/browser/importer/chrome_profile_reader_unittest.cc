// Copyright 2026 The Bhahma Authors.
//
// COMPAT-T5: the Chrome profile reader against the fixture profile
// (test/chrome_profile_fixture.h). No real Chrome profile is read.

#include "bhahma/browser/importer/chrome_profile_reader.h"

#include "base/files/file_util.h"
#include "base/files/scoped_temp_dir.h"
#include "base/strings/utf_string_conversions.h"
#include "bhahma/browser/importer/test/chrome_profile_fixture.h"
#include "testing/gtest/include/gtest/gtest.h"

namespace bhahma::importer {
namespace {

class ChromeImporterTest : public testing::Test {
 protected:
  void SetUp() override {
    ASSERT_TRUE(dir_.CreateUniqueTempDir());
    ASSERT_TRUE(test::WriteChromeFixture(dir_.GetPath()));
  }
  base::FilePath profile() const {
    return dir_.GetPath().AppendASCII("Default");
  }
  base::ScopedTempDir dir_;
};

TEST_F(ChromeImporterTest, FindsProfiles) {
  std::vector<ChromeProfileSource> profiles =
      FindChromeProfiles(dir_.GetPath());
  ASSERT_EQ(profiles.size(), 2u);
  EXPECT_EQ(profiles[0].name, "Work");
  EXPECT_EQ(profiles[0].dir, profile());
  EXPECT_EQ(profiles[1].name, "Home");
  // No Local State: just Default.
  ASSERT_TRUE(base::DeleteFile(dir_.GetPath().AppendASCII("Local State")));
  profiles = FindChromeProfiles(dir_.GetPath());
  ASSERT_EQ(profiles.size(), 1u);
  EXPECT_EQ(profiles[0].name, "Default");
  EXPECT_TRUE(FindChromeProfiles(dir_.GetPath().AppendASCII("nope")).empty());
}

TEST_F(ChromeImporterTest, ReadsBookmarks) {
  std::optional<ImportedBookmarks> bookmarks = ReadChromeBookmarks(profile());
  ASSERT_TRUE(bookmarks);
  EXPECT_EQ(bookmarks->url_count, 3u);
  ASSERT_EQ(bookmarks->bookmark_bar.children.size(), 1u);  // javascript: gone
  const ImportedBookmark& dev = bookmarks->bookmark_bar.children[0];
  EXPECT_TRUE(dev.is_folder);
  EXPECT_EQ(dev.title, u"Dev");
  ASSERT_EQ(dev.children.size(), 2u);
  EXPECT_EQ(dev.children[0].url, GURL("https://a.example/"));
  EXPECT_FALSE(dev.children[0].added.is_null());
  ASSERT_EQ(bookmarks->other.children.size(), 1u);
  EXPECT_TRUE(bookmarks->mobile.children.empty());
  EXPECT_FALSE(ReadChromeBookmarks(dir_.GetPath().AppendASCII("Profile 1")));
}

TEST_F(ChromeImporterTest, ReadsHistory) {
  HistoryResult history = ReadChromeHistory(profile());
  EXPECT_EQ(history.error, ReadError::kNone);
  ASSERT_EQ(history.rows.size(), 2u);
  EXPECT_EQ(history.rows[0].url(), GURL("https://a.example/"));
  EXPECT_EQ(history.rows[0].title(), u"A");
  EXPECT_EQ(history.rows[0].visit_count(), 5);
  EXPECT_EQ(history.rows[0].typed_count(), 2);
  EXPECT_GT(history.rows[0].last_visit(), history.rows[1].last_visit());
  EXPECT_EQ(ReadChromeHistory(profile(), 1).rows.size(), 1u);
  EXPECT_EQ(ReadChromeHistory(dir_.GetPath().AppendASCII("Profile 1")).error,
            ReadError::kMissing);
}

TEST_F(ChromeImporterTest, UnreadableHistoryIsReported) {
  ASSERT_TRUE(base::WriteFile(profile().AppendASCII("History"), "not sqlite"));
  EXPECT_EQ(ReadChromeHistory(profile()).error, ReadError::kUnreadable);
}

TEST_F(ChromeImporterTest, ReadsUserSearchEngines) {
  SearchEnginesResult engines = ReadChromeSearchEngines(profile());
  EXPECT_EQ(engines.error, ReadError::kNone);
  ASSERT_EQ(engines.engines.size(), 1u);
  EXPECT_EQ(engines.engines[0].short_name(), u"Docs");
  EXPECT_EQ(engines.engines[0].keyword(), u"docs");
  EXPECT_EQ(engines.engines[0].url(),
            "https://docs.example/search?q={searchTerms}");
}

TEST_F(ChromeImporterTest, ListsExtensions) {
  std::vector<ChromeExtension> extensions = ReadChromeExtensions(profile());
  ASSERT_EQ(extensions.size(), 2u);
  EXPECT_EQ(extensions[0].name, "Dark Reader");
  EXPECT_EQ(extensions[0].id, test::kDarkReaderId);
  EXPECT_EQ(extensions[1].name, "uBlock");
  EXPECT_EQ(WebStoreUrl(test::kUBlockId).spec(),
            std::string("https://chromewebstore.google.com/detail/") +
                test::kUBlockId);
}

TEST_F(ChromeImporterTest, LeavesChromeFilesUnchanged) {
  // The fixture's own writes may leave a journal; reading must not add one
  // or change it.
  const base::FilePath journal = profile().AppendASCII("History-journal");
  std::string journal_before;
  const bool had_journal = base::ReadFileToString(journal, &journal_before);
  std::string before;
  ASSERT_TRUE(base::ReadFileToString(profile().AppendASCII("History"), &before));
  ReadChromeHistory(profile());
  ReadChromeSearchEngines(profile());
  std::string after;
  ASSERT_TRUE(base::ReadFileToString(profile().AppendASCII("History"), &after));
  EXPECT_EQ(before, after);
  std::string journal_after;
  EXPECT_EQ(base::ReadFileToString(journal, &journal_after), had_journal);
  EXPECT_EQ(journal_before, journal_after);
}

}  // namespace
}  // namespace bhahma::importer
