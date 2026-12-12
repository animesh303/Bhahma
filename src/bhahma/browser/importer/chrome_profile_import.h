// Copyright 2026 The Bhahma Authors.
//
// Imports a Chrome profile into a Bhahma profile (COMPAT-R6): reads it on the
// thread pool (chrome_profile_reader.h), then writes on the UI thread:
//   - bookmarks into Other bookmarks > "Imported from Chrome", keeping
//     Chrome's three roots as subfolders;
//   - history through HistoryService::AddPagesWithDetails (as an imported
//     source, so it does not count as browsing here);
//   - search engines the user added in Chrome, unless the keyword exists.
// Extensions are not installed: the page lists them with Web Store links.

#ifndef BHAHMA_BROWSER_IMPORTER_CHROME_PROFILE_IMPORT_H_
#define BHAHMA_BROWSER_IMPORTER_CHROME_PROFILE_IMPORT_H_

#include <string>
#include <vector>

#include "base/files/file_path.h"
#include "base/functional/callback.h"

class Profile;

namespace bhahma::importer {

inline constexpr char16_t kImportFolderTitle[] = u"Imported from Chrome";

struct ImportOptions {
  bool bookmarks = true;
  bool history = true;
  bool search_engines = true;
};

struct ImportSummary {
  size_t bookmarks = 0;  // URLs added.
  size_t history = 0;    // URLs added or updated.
  size_t search_engines = 0;
  std::vector<std::string> errors;  // User-facing, one per failed part.
};

using ImportCallback = base::OnceCallback<void(ImportSummary)>;

void ImportChromeProfile(Profile* profile,
                         const base::FilePath& profile_dir,
                         const ImportOptions& options,
                         ImportCallback callback);

}  // namespace bhahma::importer

#endif  // BHAHMA_BROWSER_IMPORTER_CHROME_PROFILE_IMPORT_H_
