// Copyright 2026 The Bhahma Authors.

#ifndef BHAHMA_BROWSER_UI_WEBUI_PERFORMANCE_PERFORMANCE_HANDLER_H_
#define BHAHMA_BROWSER_UI_WEBUI_PERFORMANCE_PERFORMANCE_HANDLER_H_

#include <string>
#include <vector>

#include "base/memory/raw_ptr.h"
#include "bhahma/browser/ui/webui/performance/performance.mojom.h"
#include "mojo/public/cpp/bindings/pending_receiver.h"
#include "mojo/public/cpp/bindings/receiver.h"

class PrefService;

namespace bhahma {

namespace lean {
struct LeanItem;
}

class PerformanceHandler : public performance::mojom::PageHandler {
 public:
  // `profile_prefs` must outlive the handler (the WebUI's profile does).
  PerformanceHandler(
      PrefService* profile_prefs,
      PrefService* local_state,
      mojo::PendingReceiver<performance::mojom::PageHandler> receiver);
  PerformanceHandler(const PerformanceHandler&) = delete;
  PerformanceHandler& operator=(const PerformanceHandler&) = delete;
  ~PerformanceHandler() override;

  // performance::mojom::PageHandler:
  void GetItems(GetItemsCallback callback) override;
  void SetItem(const std::string& id,
               bool on,
               SetItemCallback callback) override;
  void SetChoice(const std::string& id,
                 int32_t value,
                 SetChoiceCallback callback) override;
  void ResetAll(ResetAllCallback callback) override;
  void Restart() override;

  // The current item list, as GetItems() returns it.
  std::vector<performance::mojom::ItemPtr> ListItems();
  // Returns false if the item does not exist or cannot be changed.
  bool ApplyItem(const std::string& id, bool on);
  // Returns false if the item does not exist, is not a drop-down, cannot be
  // changed, or `value` is not one of its choices.
  bool ApplyChoice(const std::string& id, int value);

 private:
  performance::mojom::ItemPtr MakeItem(const lean::LeanItem& item);
  void ResetItem(const lean::LeanItem& item);

  PrefService* GetPrefs(const lean::LeanItem& item);
  bool IsOn(const lean::LeanItem& item);
  bool IsManaged(const lean::LeanItem& item);
  bool IsOverriddenOnCommandLine(const lean::LeanItem& item);
  void RememberStartupState(const lean::LeanItem& item);
  bool IsPendingRestart(const lean::LeanItem& item);

  raw_ptr<PrefService> profile_prefs_;
  raw_ptr<PrefService> local_state_;
  mojo::Receiver<performance::mojom::PageHandler> receiver_;
};

}  // namespace bhahma

#endif  // BHAHMA_BROWSER_UI_WEBUI_PERFORMANCE_PERFORMANCE_HANDLER_H_
