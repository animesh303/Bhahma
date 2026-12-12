// Copyright 2026 The Bhahma Authors.

#include "bhahma/browser/ui/webui/import/import_handler.h"

#include <utility>

#include "base/functional/bind.h"
#include "base/strings/string_number_conversions.h"
#include "base/task/thread_pool.h"
#include "bhahma/browser/importer/chrome_profile_import.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/singleton_tabs.h"
#include "components/tabs/public/tab_interface.h"
#include "content/public/browser/web_contents.h"
#include "url/gurl.h"

namespace bhahma::import_page {

ImportHandler::ImportHandler(content::WebContents* contents,
                             mojo::PendingReceiver<mojom::PageHandler> receiver)
    : contents_(contents),
      profile_(Profile::FromBrowserContext(contents->GetBrowserContext())),
      receiver_(this, std::move(receiver)) {}

ImportHandler::~ImportHandler() {
  receiver_.reset();
}

void ImportHandler::GetSources(GetSourcesCallback callback) {
  const base::FilePath user_data_dir = importer::ChromeUserDataDir();
  base::ThreadPool::PostTaskAndReplyWithResult(
      FROM_HERE, {base::MayBlock(), base::TaskPriority::USER_VISIBLE},
      base::BindOnce(&importer::FindChromeProfiles, user_data_dir),
      base::BindOnce(&ImportHandler::OnSources, weak_factory_.GetWeakPtr(),
                     std::move(callback), user_data_dir));
}

void ImportHandler::OnSources(
    GetSourcesCallback callback,
    base::FilePath user_data_dir,
    std::vector<importer::ChromeProfileSource> sources) {
  sources_.clear();
  std::vector<mojom::SourcePtr> out;
  for (size_t i = 0; i < sources.size(); ++i) {
    const std::string id = base::NumberToString(i);
    sources_[id] = sources[i].dir;
    out.push_back(mojom::Source::New(id, sources[i].name));
  }
  std::move(callback).Run(std::move(out), user_data_dir.AsUTF8Unsafe());
}

base::FilePath ImportHandler::DirFor(const std::string& source_id) const {
  auto it = sources_.find(source_id);
  return it == sources_.end() ? base::FilePath() : it->second;
}

void ImportHandler::Import(const std::string& source_id,
                           bool bookmarks,
                           bool history,
                           bool search_engines,
                           ImportCallback callback) {
  const base::FilePath dir = DirFor(source_id);
  if (dir.empty() || importing_ || (!bookmarks && !history && !search_engines)) {
    auto result = mojom::ImportResult::New();
    result->errors.push_back(importing_ ? "An import is already running."
                                        : "Choose a profile and what to import.");
    std::move(callback).Run(std::move(result));
    return;
  }
  importing_ = true;
  importer::ImportOptions options;
  options.bookmarks = bookmarks;
  options.history = history;
  options.search_engines = search_engines;
  importer::ImportChromeProfile(
      profile_, dir, options,
      base::BindOnce(
          [](base::WeakPtr<ImportHandler> self, ImportCallback callback,
             importer::ImportSummary summary) {
            if (!self) {
              return;
            }
            self->importing_ = false;
            std::move(callback).Run(mojom::ImportResult::New(
                summary.bookmarks, summary.history, summary.search_engines,
                std::move(summary.errors)));
          },
          weak_factory_.GetWeakPtr(), std::move(callback)));
}

void ImportHandler::ListExtensions(const std::string& source_id,
                                   ListExtensionsCallback callback) {
  const base::FilePath dir = DirFor(source_id);
  if (dir.empty()) {
    std::move(callback).Run({});
    return;
  }
  base::ThreadPool::PostTaskAndReplyWithResult(
      FROM_HERE, {base::MayBlock(), base::TaskPriority::USER_VISIBLE},
      base::BindOnce(&importer::ReadChromeExtensions, dir),
      base::BindOnce(
          [](ListExtensionsCallback callback,
             std::vector<importer::ChromeExtension> extensions) {
            std::vector<mojom::ExtensionPtr> out;
            for (const importer::ChromeExtension& extension : extensions) {
              out.push_back(mojom::Extension::New(
                  extension.id, extension.name,
                  importer::WebStoreUrl(extension.id).spec()));
            }
            std::move(callback).Run(std::move(out));
          },
          std::move(callback)));
}

void ImportHandler::OpenPasswordImport() {
  tabs::TabInterface* tab = tabs::TabInterface::MaybeGetFromContents(contents_);
  BrowserWindowInterface* window = tab ? tab->GetBrowserWindowInterface() : nullptr;
  if (window) {
    ShowSingletonTab(window, GURL("chrome://password-manager/settings"));
  }
}

}  // namespace bhahma::import_page
