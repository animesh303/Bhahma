// Copyright 2026 The Bhahma Authors.
//
// bhahma://import, "Import from Google Chrome" (COMPAT-R6). Served as
// chrome://bhahma-import; hook patch 0008 registers it.

#ifndef BHAHMA_BROWSER_UI_WEBUI_IMPORT_IMPORT_UI_H_
#define BHAHMA_BROWSER_UI_WEBUI_IMPORT_IMPORT_UI_H_

#include <memory>

#include "bhahma/browser/ui/webui/import/import.mojom-forward.h"
#include "bhahma/components/url/bhahma_scheme.h"
#include "content/public/browser/webui_config.h"
#include "content/public/common/url_constants.h"
#include "mojo/public/cpp/bindings/pending_receiver.h"
#include "ui/webui/mojo_web_ui_controller.h"

namespace bhahma {

namespace import_page {
class ImportHandler;
}

class ImportUI;

class ImportUIConfig : public content::DefaultWebUIConfig<ImportUI> {
 public:
  ImportUIConfig()
      : DefaultWebUIConfig(content::kChromeUIScheme, kImportHost) {}
};

class ImportUI : public ui::MojoWebUIController {
 public:
  explicit ImportUI(content::WebUI* web_ui);
  ImportUI(const ImportUI&) = delete;
  ImportUI& operator=(const ImportUI&) = delete;
  ~ImportUI() override;

  // Registered by hook patch 0008 in the WebUI interface binders.
  void BindInterface(
      mojo::PendingReceiver<import_page::mojom::PageHandler> receiver);

 private:
  std::unique_ptr<import_page::ImportHandler> handler_;

  WEB_UI_CONTROLLER_TYPE_DECL();
};

}  // namespace bhahma

#endif  // BHAHMA_BROWSER_UI_WEBUI_IMPORT_IMPORT_UI_H_
