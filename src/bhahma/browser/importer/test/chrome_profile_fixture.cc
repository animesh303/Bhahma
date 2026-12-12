// Copyright 2026 The Bhahma Authors.

#include "bhahma/browser/importer/test/chrome_profile_fixture.h"

#include <string>
#include <vector>

#include "base/files/file_util.h"
#include "base/strings/string_number_conversions.h"
#include "base/time/time.h"
#include "sql/database.h"

namespace bhahma::importer::test {
namespace {

constexpr char kLocalState[] = R"({"profile": {"info_cache": {
    "Default": {"name": "Work"},
    "Profile 1": {"name": "Home"},
    "../evil": {"name": "Evil"},
    "Missing": {"name": "Missing"}}}})";

constexpr char kBookmarks[] = R"json({"version": 1, "roots": {
  "bookmark_bar": {"type": "folder", "name": "Bookmarks bar", "children": [
    {"type": "folder", "name": "Dev", "date_added": "13300000000000000",
     "children": [
       {"type": "url", "name": "A", "url": "https://a.example/",
        "date_added": "13300000000000000"},
       {"type": "url", "name": "B", "url": "http://b.example/"}]},
    {"type": "url", "name": "Bad", "url": "javascript:alert(1)"}]},
  "other": {"type": "folder", "name": "Other bookmarks", "children": [
    {"type": "url", "name": "C", "url": "https://c.example/"}]},
  "synced": {"type": "folder", "name": "Mobile bookmarks", "children": []}}})json";

bool WriteDatabase(const base::FilePath& path,
                   const std::vector<std::string>& statements) {
  sql::Database db(sql::Database::Tag("FirefoxImporter"));
  if (!db.Open(path)) {
    return false;
  }
  for (const std::string& statement : statements) {
    if (!db.Execute(std::string(statement))) {
      return false;
    }
  }
  return true;
}

}  // namespace

bool WriteChromeFixture(const base::FilePath& user_data_dir) {
  const base::FilePath profile = user_data_dir.AppendASCII("Default");
  if (!base::WriteFile(user_data_dir.AppendASCII("Local State"), kLocalState) ||
      !base::CreateDirectory(profile) ||
      !base::CreateDirectory(user_data_dir.AppendASCII("Profile 1")) ||
      !base::WriteFile(profile.AppendASCII("Bookmarks"), kBookmarks)) {
    return false;
  }
  // Recent visits: history drops visits older than 90 days on import.
  const auto days_ago = [](int days) {
    return base::NumberToString(
        (base::Time::Now() - base::Days(days))
            .ToDeltaSinceWindowsEpoch()
            .InMicroseconds());
  };
  if (!WriteDatabase(
          profile.AppendASCII("History"),
          {"CREATE TABLE urls(id INTEGER PRIMARY KEY, url LONGVARCHAR, "
           "title LONGVARCHAR, visit_count INTEGER, typed_count INTEGER, "
           "last_visit_time INTEGER, hidden INTEGER)",
           "INSERT INTO urls VALUES(1, 'https://a.example/', 'A', 5, 2, " +
               days_ago(1) + ", 0)",
           "INSERT INTO urls VALUES(2, 'http://b.example/', 'B', 1, 0, " +
               days_ago(3) + ", 0)",
           "INSERT INTO urls VALUES(3, 'chrome://settings/', 'S', 1, 0, " +
               days_ago(2) + ", 0)",
           "INSERT INTO urls VALUES(4, 'https://hidden.example/', 'H', 1, 0, " +
               days_ago(2) + ", 1)",
           "INSERT INTO urls VALUES(5, 'https://old.example/', 'O', 1, 0, " +
               days_ago(200) + ", 0)"})) {
    return false;
  }
  if (!WriteDatabase(
          profile.AppendASCII("Web Data"),
          {"CREATE TABLE keywords(id INTEGER PRIMARY KEY, short_name VARCHAR, "
           "keyword VARCHAR, favicon_url VARCHAR, url VARCHAR, "
           "prepopulate_id INTEGER)",
           "INSERT INTO keywords VALUES(1, 'Docs', 'docs', "
           "'https://docs.example/favicon.ico', "
           "'https://docs.example/search?q={searchTerms}', 0)",
           "INSERT INTO keywords VALUES(2, 'Google', 'google.com', '', "
           "'https://www.google.com/search?q={searchTerms}', 1)",
           "INSERT INTO keywords VALUES(3, 'Bookmarks', '@bookmarks', '', "
           "'chrome://bookmarks/?q={searchTerms}', 0)"})) {
    return false;
  }
  const base::FilePath extensions = profile.AppendASCII("Extensions");
  const base::FilePath dark = extensions.AppendASCII(kDarkReaderId)
                                  .AppendASCII("4.9_0");
  const base::FilePath ublock = extensions.AppendASCII(kUBlockId)
                                    .AppendASCII("1.60_0");
  return base::CreateDirectory(dark.AppendASCII("_locales").AppendASCII("en")) &&
         base::WriteFile(dark.AppendASCII("manifest.json"),
                         R"({"name": "__MSG_appName__", "version": "4.9"})") &&
         base::WriteFile(
             dark.AppendASCII("_locales").AppendASCII("en").AppendASCII(
                 "messages.json"),
             R"({"appName": {"message": "Dark Reader"}})") &&
         base::CreateDirectory(ublock) &&
         base::WriteFile(ublock.AppendASCII("manifest.json"),
                         R"({"name": "uBlock", "version": "1.60"})") &&
         base::CreateDirectory(extensions.AppendASCII("Temp"));
}

}  // namespace bhahma::importer::test
