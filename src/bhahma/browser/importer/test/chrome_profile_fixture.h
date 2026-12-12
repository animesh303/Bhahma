// Copyright 2026 The Bhahma Authors.
//
// A fake Chrome user data folder for the importer tests (COMPAT-T5). Tests
// never read a real Chrome profile.
//
// Profiles: "Default" ("Work") with everything below, "Profile 1" ("Home",
// empty). Local State also lists "../evil" and "Missing", which must be
// ignored.
//   Bookmarks: bar > Dev > {a, b} and a javascript: URL (skipped); other >
//              {c}. 3 importable URLs.
//   History:   https://a.example/ (newest), http://b.example/, plus a
//              chrome:// URL and a hidden row (both skipped). 2 rows.
//   Web Data:  user engine "Docs" (keyword "docs"), a built-in (prepopulated)
//              engine and a chrome:// one (both skipped). 1 engine.
//   Extensions: Dark Reader (localized name) and uBlock; a Temp folder.

#ifndef BHAHMA_BROWSER_IMPORTER_TEST_CHROME_PROFILE_FIXTURE_H_
#define BHAHMA_BROWSER_IMPORTER_TEST_CHROME_PROFILE_FIXTURE_H_

#include "base/files/file_path.h"

namespace bhahma::importer::test {

inline constexpr char kDarkReaderId[] = "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa";
inline constexpr char kUBlockId[] = "bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb";

// Writes the fixture into `user_data_dir` (which must exist).
bool WriteChromeFixture(const base::FilePath& user_data_dir);

}  // namespace bhahma::importer::test

#endif  // BHAHMA_BROWSER_IMPORTER_TEST_CHROME_PROFILE_FIXTURE_H_
