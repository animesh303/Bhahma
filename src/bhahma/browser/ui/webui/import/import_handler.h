// Copyright 2026 The Bhahma Authors.

#ifndef BHAHMA_BROWSER_UI_WEBUI_IMPORT_IMPORT_HANDLER_H_
#define BHAHMA_BROWSER_UI_WEBUI_IMPORT_IMPORT_HANDLER_H_

#include <map>
#include <string>
#include <vector>

#include "base/files/file_path.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#include "bhahma/browser/importer/chrome_profile_reader.h"
#include "bhahma/browser/ui/webui/import/import.mojom.h"
#include "mojo/public/cpp/bindings/pending_receiver.h"
#include "mojo/public/cpp/bindings/receiver.h"

class Profile;

namespace content {
class WebContents;
}

namespace bhahma::import_page {

class ImportHandler : public mojom::PageHandler {
 public:
  ImportHandler(content::WebContents* contents,
                mojo::PendingReceiver<mojom::PageHandler> receiver);
  ImportHandler(const ImportHandler&) = delete;
  ImportHandler& operator=(const ImportHandler&) = delete;
  ~ImportHandler() override;

  // mojom::PageHandler:
  void GetSources(GetSourcesCallback callback) override;
  void Import(const std::string& source_id,
              bool bookmarks,
              bool history,
              bool search_engines,
              ImportCallback callback) override;
  void ListExtensions(const std::string& source_id,
                      ListExtensionsCallback callback) override;
  void OpenPasswordImport() override;

 private:
  void OnSources(GetSourcesCallback callback,
                 base::FilePath user_data_dir,
                 std::vector<importer::ChromeProfileSource> sources);
  // The folder for an id from the last GetSources(); empty if unknown, so
  // the page can never name an arbitrary path.
  base::FilePath DirFor(const std::string& source_id) const;

  const raw_ptr<content::WebContents> contents_;
  const raw_ptr<Profile> profile_;
  mojo::Receiver<mojom::PageHandler> receiver_;
  std::map<std::string, base::FilePath> sources_;
  bool importing_ = false;
  base::WeakPtrFactory<ImportHandler> weak_factory_{this};
};

}  // namespace bhahma::import_page

#endif  // BHAHMA_BROWSER_UI_WEBUI_IMPORT_IMPORT_HANDLER_H_
