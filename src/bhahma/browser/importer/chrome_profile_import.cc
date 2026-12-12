// Copyright 2026 The Bhahma Authors.

#include "bhahma/browser/importer/chrome_profile_import.h"

#include <memory>
#include <optional>
#include <utility>

#include "base/functional/bind.h"
#include "base/memory/weak_ptr.h"
#include "base/task/thread_pool.h"
#include "bhahma/browser/importer/chrome_profile_reader.h"
#include "chrome/browser/bookmarks/bookmark_model_factory.h"
#include "chrome/browser/history/history_service_factory.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/search_engines/template_url_service_factory.h"
#include "components/bookmarks/browser/bookmark_model.h"
#include "components/bookmarks/browser/bookmark_node.h"
#include "components/history/core/browser/history_service.h"
#include "components/keyed_service/core/service_access_type.h"
#include "components/search_engines/template_url.h"
#include "components/search_engines/template_url_service.h"

namespace bhahma::importer {
namespace {

struct ChromeProfileData {
  ImportOptions options;
  std::optional<ImportedBookmarks> bookmarks;
  HistoryResult history;
  SearchEnginesResult engines;
};

ChromeProfileData ReadAll(base::FilePath dir, ImportOptions options) {
  ChromeProfileData data;
  data.options = options;
  if (options.bookmarks) {
    data.bookmarks = ReadChromeBookmarks(dir);
  }
  if (options.history) {
    data.history = ReadChromeHistory(dir);
  }
  if (options.search_engines) {
    data.engines = ReadChromeSearchEngines(dir);
  }
  return data;
}

size_t AddChildren(bookmarks::BookmarkModel* model,
                   const bookmarks::BookmarkNode* parent,
                   const std::vector<ImportedBookmark>& children) {
  size_t urls = 0;
  for (const ImportedBookmark& child : children) {
    const size_t index = parent->children().size();
    if (child.is_folder) {
      const bookmarks::BookmarkNode* folder =
          model->AddFolder(parent, index, child.title, nullptr,
                           child.added.is_null() ? std::nullopt
                                                 : std::optional(child.added));
      urls += AddChildren(model, folder, child.children);
    } else {
      model->AddURL(parent, index, child.title, child.url, nullptr,
                    child.added.is_null() ? std::nullopt
                                          : std::optional(child.added));
      ++urls;
    }
  }
  return urls;
}

size_t WriteBookmarks(Profile* profile,
                      const ImportedBookmarks& imported,
                      std::vector<std::string>& errors) {
  bookmarks::BookmarkModel* model =
      BookmarkModelFactory::GetForBrowserContext(profile);
  if (!model || !model->loaded()) {
    errors.push_back("Bookmarks are still loading. Try again in a moment.");
    return 0;
  }
  if (imported.url_count == 0) {
    return 0;
  }
  const bookmarks::BookmarkNode* other = model->other_node();
  const bookmarks::BookmarkNode* top = model->AddFolder(
      other, other->children().size(), kImportFolderTitle);
  size_t urls = 0;
  const std::pair<const char16_t*, const ImportedBookmark*> kRoots[] = {
      {u"Bookmarks bar", &imported.bookmark_bar},
      {u"Other bookmarks", &imported.other},
      {u"Mobile bookmarks", &imported.mobile}};
  for (const auto& [title, root] : kRoots) {
    if (root->children.empty()) {
      continue;
    }
    const bookmarks::BookmarkNode* folder =
        model->AddFolder(top, top->children().size(), title);
    urls += AddChildren(model, folder, root->children);
  }
  return urls;
}

std::string ReadErrorText(ReadError error, const char* what) {
  return std::string("Couldn't read Chrome's ") + what +
         ". Close Chrome and try again.";
}

// Waits for the TemplateURLService to load, then adds the engines.
class EngineWriter {
 public:
  static void Write(Profile* profile,
                    std::vector<TemplateURLData> engines,
                    base::OnceCallback<void(size_t)> done) {
    TemplateURLService* service =
        TemplateURLServiceFactory::GetForProfile(profile);
    if (!service) {
      std::move(done).Run(0);
      return;
    }
    if (service->loaded()) {
      std::move(done).Run(Add(service, engines));
      return;
    }
    // Owns itself until the service has loaded.
    auto* writer = new EngineWriter(profile->GetWeakPtr(), std::move(engines),
                                    std::move(done));
    writer->subscription_ = service->RegisterOnLoadedCallback(
        base::BindOnce(&EngineWriter::OnLoaded, base::Unretained(writer)));
    service->Load();
  }

 private:
  EngineWriter(base::WeakPtr<Profile> profile,
               std::vector<TemplateURLData> engines,
               base::OnceCallback<void(size_t)> done)
      : profile_(std::move(profile)),
        engines_(std::move(engines)),
        done_(std::move(done)) {}

  static size_t Add(TemplateURLService* service,
                    const std::vector<TemplateURLData>& engines) {
    size_t added = 0;
    for (const TemplateURLData& data : engines) {
      if (service->GetTemplateURLForKeyword(data.keyword())) {
        continue;  // The user already has this keyword.
      }
      if (service->Add(std::make_unique<TemplateURL>(data))) {
        ++added;
      }
    }
    return added;
  }

  void OnLoaded() {
    TemplateURLService* service =
        profile_ ? TemplateURLServiceFactory::GetForProfile(profile_.get())
                 : nullptr;
    std::move(done_).Run(service ? Add(service, engines_) : 0);
    delete this;
  }

  base::WeakPtr<Profile> profile_;
  std::vector<TemplateURLData> engines_;
  base::OnceCallback<void(size_t)> done_;
  base::CallbackListSubscription subscription_;
};

void Write(base::WeakPtr<Profile> profile,
           ImportCallback callback,
           ChromeProfileData data) {
  ImportSummary summary;
  if (!profile) {
    std::move(callback).Run(std::move(summary));
    return;
  }
  if (data.options.bookmarks) {
    if (data.bookmarks) {
      summary.bookmarks =
          WriteBookmarks(profile.get(), *data.bookmarks, summary.errors);
    } else {
      summary.errors.push_back(
          "No bookmarks were found in this Chrome profile.");
    }
  }
  if (data.options.history) {
    if (data.history.error == ReadError::kUnreadable) {
      summary.errors.push_back(ReadErrorText(data.history.error, "history"));
    } else if (!data.history.rows.empty()) {
      if (history::HistoryService* history =
              HistoryServiceFactory::GetForProfile(
                  profile.get(), ServiceAccessType::EXPLICIT_ACCESS)) {
        // There is no "Chrome" source; any imported source keeps these out
        // of the counts of pages browsed here.
        history->AddPagesWithDetails(data.history.rows,
                                     history::SOURCE_OS_MIGRATION_IMPORTED);
        summary.history = data.history.rows.size();
      }
    }
  }
  if (!data.options.search_engines) {
    std::move(callback).Run(std::move(summary));
    return;
  }
  if (data.engines.error == ReadError::kUnreadable) {
    summary.errors.push_back(
        ReadErrorText(data.engines.error, "search engines"));
  }
  EngineWriter::Write(
      profile.get(), std::move(data.engines.engines),
      base::BindOnce(
          [](ImportSummary summary, ImportCallback callback, size_t added) {
            summary.search_engines = added;
            std::move(callback).Run(std::move(summary));
          },
          std::move(summary), std::move(callback)));
}

}  // namespace

void ImportChromeProfile(Profile* profile,
                         const base::FilePath& profile_dir,
                         const ImportOptions& options,
                         ImportCallback callback) {
  base::ThreadPool::PostTaskAndReplyWithResult(
      FROM_HERE,
      {base::MayBlock(), base::TaskPriority::USER_VISIBLE,
       base::TaskShutdownBehavior::CONTINUE_ON_SHUTDOWN},
      base::BindOnce(&ReadAll, profile_dir, options),
      base::BindOnce(&Write, profile->GetWeakPtr(), std::move(callback)));
}

}  // namespace bhahma::importer
