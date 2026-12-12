// Copyright 2026 The Bhahma Authors.
//
// Reads a Google Chrome profile for "Import from Google Chrome" (COMPAT-R6):
// bookmarks, history, search engines and the installed extensions. Reading
// only: the files are opened read-only (History and Web Data from temporary
// copies), nothing in the Chrome profile is changed, and passwords are never
// read (Chrome's app-bound encryption; the page explains the CSV route).
// Every function here blocks: call on a MayBlock sequence.

#ifndef BHAHMA_BROWSER_IMPORTER_CHROME_PROFILE_READER_H_
#define BHAHMA_BROWSER_IMPORTER_CHROME_PROFILE_READER_H_

#include <optional>
#include <string>
#include <vector>

#include "base/files/file_path.h"
#include "base/time/time.h"
#include "components/history/core/browser/url_row.h"
#include "components/search_engines/template_url_data.h"
#include "url/gurl.h"

namespace bhahma::importer {

// At most this many history URLs are imported (most recent first).
inline constexpr size_t kMaxHistoryUrls = 100000;
// Chrome history older than this is not imported (history would drop it).
inline constexpr base::TimeDelta kHistoryKeepPeriod = base::Days(90);

// One profile folder in Chrome's user data directory.
struct ChromeProfileSource {
  base::FilePath dir;
  std::string name;  // As Chrome shows it ("Person 1"), else the folder name.
};

// %LOCALAPPDATA%\Google\Chrome\User Data, or the test override.
base::FilePath ChromeUserDataDir();
void SetChromeUserDataDirForTesting(const base::FilePath& dir);

// Profiles listed in `user_data_dir`/Local State that have a folder, in
// Local State order; "Default" alone when Local State is missing.
std::vector<ChromeProfileSource> FindChromeProfiles(
    const base::FilePath& user_data_dir);

struct ImportedBookmark {
  bool is_folder = false;
  std::u16string title;
  GURL url;  // Only for URLs; only http, https, ftp and file are kept.
  base::Time added;
  std::vector<ImportedBookmark> children;
};

struct ImportedBookmarks {
  // Chrome's three roots, as folders (their children may be empty).
  ImportedBookmark bookmark_bar;
  ImportedBookmark other;
  ImportedBookmark mobile;
  size_t url_count = 0;
};

// Reads `Bookmarks` and `AccountBookmarks` (the bookmarks of a signed-in,
// syncing profile) and merges them: same-titled folders are merged and a URL
// already in a folder is skipped. Nullopt if neither file exists or parses.
std::optional<ImportedBookmarks> ReadChromeBookmarks(
    const base::FilePath& profile_dir);
// The URLs in `node` and below (1 for a URL).
size_t CountBookmarkUrls(const ImportedBookmark& node);

enum class ReadError { kNone, kMissing, kUnreadable };

struct HistoryResult {
  ReadError error = ReadError::kNone;
  history::URLRows rows;  // Most recent first, visible web URLs only.
};
HistoryResult ReadChromeHistory(const base::FilePath& profile_dir,
                                size_t max_urls = kMaxHistoryUrls);

struct SearchEnginesResult {
  ReadError error = ReadError::kNone;
  // Engines the user added (not Chrome's built-in ones), with http(s)
  // {searchTerms} URLs.
  std::vector<TemplateURLData> engines;
};
SearchEnginesResult ReadChromeSearchEngines(const base::FilePath& profile_dir);

struct ChromeExtension {
  std::string id;
  std::string name;  // From the manifest (localized name in English when the
                     // manifest uses __MSG_), else the id.
};
// Extensions/<32-letter id>/<version>/manifest.json, sorted by name.
std::vector<ChromeExtension> ReadChromeExtensions(
    const base::FilePath& profile_dir);

// The Chrome Web Store page for an extension id.
GURL WebStoreUrl(const std::string& extension_id);

}  // namespace bhahma::importer

#endif  // BHAHMA_BROWSER_IMPORTER_CHROME_PROFILE_READER_H_
