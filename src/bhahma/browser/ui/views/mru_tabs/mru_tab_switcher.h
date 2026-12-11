// Copyright 2026 The Bhahma Authors.
//
// MRU tab switching (NAV-R8). Chromium 160 has "Ctrl+Tab goes to the most
// recently used tab" (pref browser.ctrl_tab_mru, which Bhahma turns on), but
// each press only toggles between the two most recent tabs. This switcher lets
// the user hold Ctrl and press Tab repeatedly to go further back, with an
// overlay listing the recent tabs; releasing Ctrl activates the chosen one.
// A single Ctrl+Tab and release still goes to the previous tab (AC1).

#ifndef BHAHMA_BROWSER_UI_VIEWS_MRU_TABS_MRU_TAB_SWITCHER_H_
#define BHAHMA_BROWSER_UI_VIEWS_MRU_TABS_MRU_TAB_SWITCHER_H_

#include <memory>
#include <vector>

#include "base/callback_list.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#include "base/scoped_observation.h"
#include "base/timer/timer.h"
#include "components/tabs/public/tab_interface.h"
#include "ui/events/event_observer.h"
#include "ui/views/widget/widget.h"
#include "ui/views/widget/widget_observer.h"

class BrowserWindowInterface;

namespace views {
class EventMonitor;
}

namespace bhahma::mru_tabs {

class MruSwitcherView;

// Called by hook patch 0015 from the Ctrl+Tab and Ctrl+Shift+Tab actions when
// browser.ctrl_tab_mru is on. Returns false if it did nothing (fewer than two
// tabs), so the caller can fall back to Chromium.
bool CycleTabs(BrowserWindowInterface* browser,
               bool forward,
               bool from_keyboard);

// The tabs of `browser` in most-recently-used order, the active tab first.
std::vector<tabs::TabInterface*> GetMruTabs(BrowserWindowInterface* browser);

class MruTabSwitcher : public ui::EventObserver, public views::WidgetObserver {
 public:
  // How many tabs the overlay lists.
  static constexpr size_t kMaxShown = 8;

  static MruTabSwitcher* GetOrCreate(BrowserWindowInterface* browser);
  static MruTabSwitcher* Get(BrowserWindowInterface* browser);

  MruTabSwitcher(const MruTabSwitcher&) = delete;
  MruTabSwitcher& operator=(const MruTabSwitcher&) = delete;
  ~MruTabSwitcher() override;

  bool Cycle(bool forward, bool from_keyboard);

  // Ends the cycle and activates the selected tab (Ctrl released).
  void Commit();
  // Ends the cycle without switching (Esc).
  void Cancel();

  bool cycling() const { return !tabs_.empty(); }
  size_t selected_index() const { return selected_; }
  views::Widget* overlay_for_testing() { return overlay_widget_.get(); }
  void ShowOverlayNowForTesting();

  // ui::EventObserver:
  void OnEvent(const ui::Event& event) override;

  // views::WidgetObserver:
  void OnWidgetActivationChanged(views::Widget* widget, bool active) override;

 private:
  explicit MruTabSwitcher(BrowserWindowInterface* browser);

  void ShowOverlay();
  void End(bool activate);

  raw_ptr<BrowserWindowInterface> browser_;
  // The cycle's snapshot of the MRU order, as handles: a tab closed during the
  // cycle resolves to null and is skipped.
  std::vector<tabs::TabHandle> tabs_;
  size_t selected_ = 0;

  // A quick Ctrl+Tab and release switches without the overlay flashing.
  base::OneShotTimer overlay_timer_;
  std::unique_ptr<views::Widget> overlay_widget_;
  raw_ptr<MruSwitcherView> overlay_view_ = nullptr;

  std::unique_ptr<views::EventMonitor> event_monitor_;
  base::ScopedObservation<views::Widget, views::WidgetObserver>
      browser_widget_observation_{this};
  base::CallbackListSubscription browser_did_close_subscription_;
  base::WeakPtrFactory<MruTabSwitcher> weak_factory_{this};
};

}  // namespace bhahma::mru_tabs

#endif  // BHAHMA_BROWSER_UI_VIEWS_MRU_TABS_MRU_TAB_SWITCHER_H_
