// Copyright 2026 The Bhahma Authors.
//
// Optional toolbar indicator of the active tab's memory (LEAN-R12). Off by
// default (bhahma.lean.show_tab_memory). While off it is hidden and holds no
// subscriptions. While on it shows the samples TabResourceUsageCollector
// already takes for tab hover cards, so it adds no timers (AC1). Clicking it
// opens bhahma://performance. Added to the toolbar by hook patch 0010.

#ifndef BHAHMA_BROWSER_UI_VIEWS_TOOLBAR_TAB_MEMORY_BUTTON_H_
#define BHAHMA_BROWSER_UI_VIEWS_TOOLBAR_TAB_MEMORY_BUTTON_H_

#include "base/byte_size.h"
#include "base/callback_list.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/scoped_refptr.h"
#include "chrome/browser/ui/views/toolbar/toolbar_button.h"
#include "components/prefs/pref_change_registrar.h"
#include "ui/base/interaction/element_identifier.h"
#include "ui/base/metadata/metadata_header_macros.h"

class BrowserWindowInterface;
class TabResourceUsage;

namespace bhahma {

DECLARE_ELEMENT_IDENTIFIER_VALUE(kTabMemoryButtonElementId);

class TabMemoryButton : public ToolbarButton {
  METADATA_HEADER(TabMemoryButton, ToolbarButton)

 public:
  explicit TabMemoryButton(BrowserWindowInterface* browser);
  TabMemoryButton(const TabMemoryButton&) = delete;
  TabMemoryButton& operator=(const TabMemoryButton&) = delete;
  ~TabMemoryButton() override;

 private:
  void OnPrefChanged();
  void WatchActiveTab();
  void OnResourceUsageChanged(scoped_refptr<const TabResourceUsage> usage);
  void ShowUsage(base::ByteSize usage);
  void OnClicked();

  raw_ptr<BrowserWindowInterface> browser_;
  PrefChangeRegistrar pref_registrar_;
  // Both empty while the indicator is off.
  base::CallbackListSubscription active_tab_subscription_;
  base::CallbackListSubscription usage_subscription_;
};

}  // namespace bhahma

#endif  // BHAHMA_BROWSER_UI_VIEWS_TOOLBAR_TAB_MEMORY_BUTTON_H_
