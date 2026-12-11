// Copyright 2026 The Bhahma Authors.
//
// bhahma://performance (LEAN-R9): every lean catalog item with its state, a
// toggle and a cost note. Served as chrome://bhahma-performance; the bhahma://
// alias maps to it.

#ifndef BHAHMA_BROWSER_UI_WEBUI_PERFORMANCE_PERFORMANCE_UI_H_
#define BHAHMA_BROWSER_UI_WEBUI_PERFORMANCE_PERFORMANCE_UI_H_

#include <memory>

#include "bhahma/browser/ui/webui/performance/performance.mojom-forward.h"
#include "content/public/browser/webui_config.h"
#include "content/public/common/url_constants.h"
#include "mojo/public/cpp/bindings/pending_receiver.h"
#include "ui/webui/mojo_web_ui_controller.h"

namespace bhahma {

inline constexpr char kPerformanceHost[] = "bhahma-performance";
inline constexpr char kPerformanceURL[] = "chrome://bhahma-performance/";

class PerformanceHandler;
class PerformanceUI;

class PerformanceUIConfig : public content::DefaultWebUIConfig<PerformanceUI> {
 public:
  PerformanceUIConfig()
      : DefaultWebUIConfig(content::kChromeUIScheme, kPerformanceHost) {}
};

class PerformanceUI : public ui::MojoWebUIController {
 public:
  explicit PerformanceUI(content::WebUI* web_ui);
  PerformanceUI(const PerformanceUI&) = delete;
  PerformanceUI& operator=(const PerformanceUI&) = delete;
  ~PerformanceUI() override;

  // Registered by hook patch 0008 in the WebUI interface binders.
  void BindInterface(
      mojo::PendingReceiver<performance::mojom::PageHandler> receiver);

 private:
  std::unique_ptr<PerformanceHandler> handler_;

  WEB_UI_CONTROLLER_TYPE_DECL();
};

}  // namespace bhahma

#endif  // BHAHMA_BROWSER_UI_WEBUI_PERFORMANCE_PERFORMANCE_UI_H_
