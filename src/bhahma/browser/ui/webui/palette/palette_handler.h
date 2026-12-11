// Copyright 2026 The Bhahma Authors.
//
// Browser side of the command palette (NAV-R5): collects results from the
// providers (open tabs, browser commands, bookmarks, history, settings pages),
// ranks them with the fuzzy matcher and runs the chosen one.

#ifndef BHAHMA_BROWSER_UI_WEBUI_PALETTE_PALETTE_HANDLER_H_
#define BHAHMA_BROWSER_UI_WEBUI_PALETTE_PALETTE_HANDLER_H_

#include <string>
#include <vector>

#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#include "base/task/cancelable_task_tracker.h"
#include "bhahma/browser/ui/webui/palette/palette.mojom.h"
#include "mojo/public/cpp/bindings/receiver.h"
#include "url/gurl.h"

class BrowserWindowInterface;
class TopChromeWebUIController;

namespace history {
class QueryResults;
}

namespace bhahma::palette {

class PaletteHandler : public mojom::PageHandler {
 public:
  PaletteHandler(TopChromeWebUIController* webui_controller,
                 mojo::PendingReceiver<mojom::PageHandler> receiver);
  PaletteHandler(const PaletteHandler&) = delete;
  PaletteHandler& operator=(const PaletteHandler&) = delete;
  ~PaletteHandler() override;

  // mojom::PageHandler:
  void Query(const std::string& query, QueryCallback callback) override;
  void Activate(const std::string& id) override;
  void ShowUI() override;
  void Close() override;

  // For tests: the cached history entries, loaded once per handler.
  bool history_loaded_for_testing() const { return history_loaded_; }

 private:
  struct HistoryEntry {
    std::u16string title;
    GURL url;
  };

  // The window the palette was opened from; null if it went away.
  BrowserWindowInterface* GetBrowser();
  void LoadHistory();
  void OnHistoryLoaded(history::QueryResults results);
  std::vector<mojom::ResultPtr> Collect(const std::u16string& query);

  raw_ptr<TopChromeWebUIController> webui_controller_;
  mojo::Receiver<mojom::PageHandler> receiver_;

  bool history_requested_ = false;
  bool history_loaded_ = false;
  std::vector<HistoryEntry> history_;
  // A query that arrived before history finished loading; answered then.
  std::u16string pending_query_;
  QueryCallback pending_callback_;
  base::CancelableTaskTracker history_tracker_;

  base::WeakPtrFactory<PaletteHandler> weak_factory_{this};
};

}  // namespace bhahma::palette

#endif  // BHAHMA_BROWSER_UI_WEBUI_PALETTE_PALETTE_HANDLER_H_
