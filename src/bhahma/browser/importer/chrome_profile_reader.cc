// Copyright 2026 The Bhahma Authors.

#include "bhahma/browser/importer/chrome_profile_reader.h"

#include <algorithm>
#include <utility>

#include "base/base_paths_win.h"
#include "base/files/file_enumerator.h"
#include "base/files/file_util.h"
#include "base/files/scoped_temp_dir.h"
#include "base/json/json_reader.h"
#include "base/no_destructor.h"
#include "base/path_service.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "base/threading/scoped_blocking_call.h"
#include "base/values.h"
#include "sql/database.h"
#include "sql/statement.h"

namespace bhahma::importer {
namespace {

// The JSON files read here are small; this guards against a corrupt one.
constexpr int64_t kMaxJsonBytes = 64 * 1024 * 1024;

base::FilePath& TestUserDataDir() {
  static base::NoDestructor<base::FilePath> dir;
  return *dir;
}

std::optional<base::DictValue> ReadJsonDict(const base::FilePath& path) {
  std::string text;
  if (!base::ReadFileToStringWithMaxSize(path, &text, kMaxJsonBytes)) {
    return std::nullopt;
  }
  return base::JSONReader::ReadDict(text, base::JSON_PARSE_RFC);
}

// Chrome stores times as microseconds since 1601-01-01 (as strings in JSON).
base::Time ChromeTime(int64_t micros) {
  return micros > 0 ? base::Time::FromDeltaSinceWindowsEpoch(
                          base::Microseconds(micros))
                    : base::Time();
}

base::Time ChromeTime(const std::string* text) {
  int64_t micros = 0;
  return text && base::StringToInt64(*text, &micros) ? ChromeTime(micros)
                                                     : base::Time();
}

bool IsImportableUrl(const GURL& url) {
  return url.is_valid() && (url.SchemeIsHTTPOrHTTPS() ||
                            url.SchemeIs("ftp") || url.SchemeIsFile());
}

// Converts one Chrome bookmark node; false for nodes to skip.
bool ConvertBookmark(const base::DictValue& node,
                     int depth,
                     ImportedBookmark& out,
                     size_t& url_count) {
  const std::string* type = node.FindString("type");
  const std::string* name = node.FindString("name");
  out.title = name ? base::UTF8ToUTF16(*name) : std::u16string();
  out.added = ChromeTime(node.FindString("date_added"));
  if (type && *type == "url") {
    const std::string* url = node.FindString("url");
    out.url = url ? GURL(*url) : GURL();
    if (!IsImportableUrl(out.url)) {
      return false;
    }
    ++url_count;
    return true;
  }
  if (!type || *type != "folder" || depth > 64) {
    return false;
  }
  out.is_folder = true;
  if (const base::ListValue* children = node.FindList("children")) {
    for (const base::Value& child : *children) {
      if (!child.is_dict()) {
        continue;
      }
      ImportedBookmark converted;
      if (ConvertBookmark(child.GetDict(), depth + 1, converted, url_count)) {
        out.children.push_back(std::move(converted));
      }
    }
  }
  return true;
}

// Opens a temporary copy of a Chrome SQLite file: Chrome may hold the
// original open (and locked) while it runs.
struct CopiedDatabase {
  base::ScopedTempDir dir;
  std::unique_ptr<sql::Database> db;
};

ReadError OpenCopy(const base::FilePath& source, CopiedDatabase& out) {
  if (!base::PathExists(source)) {
    return ReadError::kMissing;
  }
  if (!out.dir.CreateUniqueTempDir()) {
    return ReadError::kUnreadable;
  }
  const base::FilePath copy = out.dir.GetPath().Append(source.BaseName());
  if (!base::CopyFile(source, copy)) {
    return ReadError::kUnreadable;
  }
  out.db = std::make_unique<sql::Database>(
      sql::DatabaseOptions(), sql::Database::Tag("FirefoxImporter"));
  if (!out.db->Open(copy)) {
    return ReadError::kUnreadable;
  }
  return ReadError::kNone;
}

}  // namespace

base::FilePath ChromeUserDataDir() {
  if (!TestUserDataDir().empty()) {
    return TestUserDataDir();
  }
  base::FilePath local_app_data;
  if (!base::PathService::Get(base::DIR_LOCAL_APP_DATA, &local_app_data)) {
    return base::FilePath();
  }
  return local_app_data.AppendASCII("Google")
      .AppendASCII("Chrome")
      .AppendASCII("User Data");
}

void SetChromeUserDataDirForTesting(const base::FilePath& dir) {
  TestUserDataDir() = dir;
}

std::vector<ChromeProfileSource> FindChromeProfiles(
    const base::FilePath& user_data_dir) {
  base::ScopedBlockingCall blocking(FROM_HERE, base::BlockingType::MAY_BLOCK);
  std::vector<ChromeProfileSource> profiles;
  if (user_data_dir.empty()) {
    return profiles;
  }
  std::optional<base::DictValue> local_state =
      ReadJsonDict(user_data_dir.AppendASCII("Local State"));
  const base::DictValue* cache =
      local_state ? local_state->FindDictByDottedPath("profile.info_cache")
                  : nullptr;
  if (cache) {
    for (const auto [folder, info] : *cache) {
      // Only plain folder names, never a path out of the user data dir.
      if (folder.empty() || folder.find_first_of("/\\:") != std::string::npos ||
          folder == "." || folder == "..") {
        continue;
      }
      const base::FilePath dir = user_data_dir.AppendASCII(folder);
      if (!base::DirectoryExists(dir)) {
        continue;
      }
      const std::string* name =
          info.is_dict() ? info.GetDict().FindString("name") : nullptr;
      profiles.push_back({dir, name && !name->empty() ? *name : folder});
    }
  }
  if (profiles.empty()) {
    const base::FilePath dir = user_data_dir.AppendASCII("Default");
    if (base::DirectoryExists(dir)) {
      profiles.push_back({dir, "Default"});
    }
  }
  return profiles;
}

namespace {

// Chrome's bookmark files: local bookmarks, and (signed in with bookmark
// sync, Chrome 128+) the account's bookmarks, which Chrome shows alongside.
constexpr const char* kBookmarkFiles[] = {"Bookmarks", "AccountBookmarks"};

std::optional<ImportedBookmarks> ReadBookmarkFile(const base::FilePath& path) {
  std::optional<base::DictValue> file = ReadJsonDict(path);
  const base::DictValue* roots = file ? file->FindDict("roots") : nullptr;
  if (!roots) {
    return std::nullopt;
  }
  ImportedBookmarks out;
  const std::pair<const char*, ImportedBookmark*> kRoots[] = {
      {"bookmark_bar", &out.bookmark_bar},
      {"other", &out.other},
      {"synced", &out.mobile}};
  for (const auto& [key, root] : kRoots) {
    root->is_folder = true;
    if (const base::DictValue* node = roots->FindDict(key)) {
      ConvertBookmark(*node, 0, *root, out.url_count);
    }
  }
  return out;
}

// Adds `from`'s children to `into`: a folder with the same title is merged,
// a URL already in the same folder is skipped. Returns the URLs added.
size_t MergeBookmarks(ImportedBookmark& into, ImportedBookmark&& from) {
  size_t added = 0;
  for (ImportedBookmark& child : from.children) {
    auto same = std::ranges::find_if(into.children, [&](const auto& mine) {
      return child.is_folder
                 ? mine.is_folder && mine.title == child.title
                 : !mine.is_folder && mine.url == child.url;
    });
    if (child.is_folder && same != into.children.end()) {
      added += MergeBookmarks(*same, std::move(child));
    } else if (child.is_folder) {
      added += CountBookmarkUrls(child);
      into.children.push_back(std::move(child));
    } else if (same == into.children.end()) {
      ++added;
      into.children.push_back(std::move(child));
    }
  }
  return added;
}

}  // namespace

size_t CountBookmarkUrls(const ImportedBookmark& node) {
  if (!node.is_folder) {
    return 1;
  }
  size_t count = 0;
  for (const ImportedBookmark& child : node.children) {
    count += CountBookmarkUrls(child);
  }
  return count;
}

std::optional<ImportedBookmarks> ReadChromeBookmarks(
    const base::FilePath& profile_dir) {
  base::ScopedBlockingCall blocking(FROM_HERE, base::BlockingType::MAY_BLOCK);
  std::optional<ImportedBookmarks> out;
  for (const char* name : kBookmarkFiles) {
    std::optional<ImportedBookmarks> file =
        ReadBookmarkFile(profile_dir.AppendASCII(name));
    if (!file) {
      continue;
    }
    if (!out) {
      out = std::move(file);
      continue;
    }
    out->url_count +=
        MergeBookmarks(out->bookmark_bar, std::move(file->bookmark_bar)) +
        MergeBookmarks(out->other, std::move(file->other)) +
        MergeBookmarks(out->mobile, std::move(file->mobile));
  }
  return out;
}

HistoryResult ReadChromeHistory(const base::FilePath& profile_dir,
                                size_t max_urls) {
  base::ScopedBlockingCall blocking(FROM_HERE, base::BlockingType::MAY_BLOCK);
  HistoryResult result;
  CopiedDatabase copy;
  result.error = OpenCopy(profile_dir.AppendASCII("History"), copy);
  if (result.error != ReadError::kNone) {
    return result;
  }
  if (!copy.db->DoesTableExist("urls")) {
    result.error = ReadError::kUnreadable;
    return result;
  }
  sql::Statement statement(copy.db->GetUniqueStatement(
      "SELECT url, title, visit_count, typed_count, last_visit_time FROM urls "
      "WHERE hidden = 0 AND last_visit_time >= ? "
      "ORDER BY last_visit_time DESC LIMIT ?"));
  // History keeps 90 days and drops older visits on import; leave them out
  // so the reported count is what lands in history.
  statement.BindInt64(0, (base::Time::Now() - kHistoryKeepPeriod)
                             .ToDeltaSinceWindowsEpoch()
                             .InMicroseconds());
  statement.BindInt64(1, static_cast<int64_t>(max_urls));
  while (statement.Step()) {
    GURL url(statement.ColumnString(0));
    if (!url.is_valid() || !url.SchemeIsHTTPOrHTTPS()) {
      continue;
    }
    history::URLRow row(url);
    row.set_title(statement.ColumnString16(1));
    row.set_visit_count(std::max(1, statement.ColumnInt(2)));
    row.set_typed_count(statement.ColumnInt(3));
    row.set_last_visit(ChromeTime(statement.ColumnInt64(4)));
    result.rows.push_back(std::move(row));
  }
  if (!statement.Succeeded()) {
    result.error = ReadError::kUnreadable;
    result.rows.clear();
  }
  return result;
}

SearchEnginesResult ReadChromeSearchEngines(const base::FilePath& profile_dir) {
  base::ScopedBlockingCall blocking(FROM_HERE, base::BlockingType::MAY_BLOCK);
  SearchEnginesResult result;
  CopiedDatabase copy;
  result.error = OpenCopy(profile_dir.AppendASCII("Web Data"), copy);
  if (result.error != ReadError::kNone) {
    return result;
  }
  if (!copy.db->DoesTableExist("keywords") ||
      !copy.db->DoesColumnExist("keywords", "prepopulate_id")) {
    result.error = ReadError::kUnreadable;
    return result;
  }
  // prepopulate_id 0: engines the user (or a site) added, not Chrome's list.
  sql::Statement statement(copy.db->GetUniqueStatement(
      "SELECT short_name, keyword, url, favicon_url FROM keywords "
      "WHERE prepopulate_id = 0"));
  while (statement.Step()) {
    const std::u16string short_name = statement.ColumnString16(0);
    const std::u16string keyword = statement.ColumnString16(1);
    const std::string url = statement.ColumnString(2);
    // Web search URLs only (Chrome's built-in @tabs etc. are chrome://).
    const GURL parsed(url);
    if (short_name.empty() || keyword.empty() ||
        !parsed.SchemeIsHTTPOrHTTPS() ||
        url.find("{searchTerms}") == std::string::npos) {
      continue;
    }
    TemplateURLData data;
    data.SetShortName(short_name);
    data.SetKeyword(keyword);
    data.SetURL(url);
    data.favicon_url = GURL(statement.ColumnString(3));
    data.safe_for_autoreplace = false;
    result.engines.push_back(std::move(data));
  }
  return result;
}

std::vector<ChromeExtension> ReadChromeExtensions(
    const base::FilePath& profile_dir) {
  base::ScopedBlockingCall blocking(FROM_HERE, base::BlockingType::MAY_BLOCK);
  std::vector<ChromeExtension> extensions;
  base::FileEnumerator ids(profile_dir.AppendASCII("Extensions"),
                           /*recursive=*/false,
                           base::FileEnumerator::DIRECTORIES);
  for (base::FilePath id_dir = ids.Next(); !id_dir.empty();
       id_dir = ids.Next()) {
    const std::string id = id_dir.BaseName().AsUTF8Unsafe();
    if (id.size() != 32 || !std::all_of(id.begin(), id.end(), [](char c) {
          return c >= 'a' && c <= 'p';
        })) {
      continue;  // Not an extension id ("Temp" and the like).
    }
    // The first version folder with a manifest.
    base::FileEnumerator versions(id_dir, /*recursive=*/false,
                                  base::FileEnumerator::DIRECTORIES);
    for (base::FilePath version = versions.Next(); !version.empty();
         version = versions.Next()) {
      std::optional<base::DictValue> manifest =
          ReadJsonDict(version.AppendASCII("manifest.json"));
      if (!manifest) {
        continue;
      }
      std::string name = id;
      if (const std::string* raw = manifest->FindString("name")) {
        name = *raw;
        // "__MSG_appName__": look it up in the English messages.
        if (name.starts_with("__MSG_") && name.ends_with("__") &&
            name.size() > 8) {
          const std::string key = name.substr(6, name.size() - 8);
          std::string localized;
          for (const char* locale : {"en", "en_US", "en_GB"}) {
            std::optional<base::DictValue> messages =
                ReadJsonDict(version.AppendASCII("_locales")
                                 .AppendASCII(locale)
                                 .AppendASCII("messages.json"));
            if (!messages) {
              continue;
            }
            for (const auto [message_key, value] : *messages) {
              if (base::EqualsCaseInsensitiveASCII(message_key, key) &&
                  value.is_dict()) {
                if (const std::string* text =
                        value.GetDict().FindString("message")) {
                  localized = *text;
                }
              }
            }
            if (!localized.empty()) {
              break;
            }
          }
          name = localized.empty() ? id : localized;
        }
      }
      extensions.push_back({id, name});
      break;
    }
  }
  std::sort(extensions.begin(), extensions.end(),
            [](const ChromeExtension& a, const ChromeExtension& b) {
              return base::CompareCaseInsensitiveASCII(a.name, b.name) < 0;
            });
  return extensions;
}

GURL WebStoreUrl(const std::string& extension_id) {
  return GURL("https://chromewebstore.google.com/detail/" + extension_id);
}

}  // namespace bhahma::importer
