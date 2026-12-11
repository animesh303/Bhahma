// Copyright 2026 The Bhahma Authors.

#include "bhahma/browser/ui/views/mru_tabs/mru_tab_switcher.h"

#include <algorithm>
#include <map>
#include <string>
#include <utility>

#include "base/no_destructor.h"
#include "base/time/time.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/browser/ui/views/frame/browser_view.h"
#include "content/public/browser/web_contents.h"
#include "ui/base/metadata/metadata_header_macros.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/color/color_id.h"
#include "ui/events/event.h"
#include "ui/events/keycodes/keyboard_codes.h"
#include "ui/gfx/geometry/insets.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/gfx/text_elider.h"
#include "ui/views/background.h"
#include "ui/views/border.h"
#include "ui/views/controls/label.h"
#include "ui/views/event_monitor.h"
#include "ui/views/layout/box_layout.h"
#include "ui/views/view.h"

namespace bhahma::mru_tabs {
namespace {

// A Ctrl+Tab released within this time switches without showing the overlay.
constexpr base::TimeDelta kOverlayDelay = base::Milliseconds(150);
constexpr int kOverlayWidth = 420;
constexpr int kRowHeight = 32;
constexpr int kPadding = 8;
constexpr float kCornerRadius = 8.0f;

using SwitcherMap =
    std::map<BrowserWindowInterface*, std::unique_ptr<MruTabSwitcher>>;

SwitcherMap& Switchers() {
  static base::NoDestructor<SwitcherMap> switchers;
  return *switchers;
}

}  // namespace

// The overlay: one row per recent tab, the selected row highlighted.
class MruSwitcherView : public views::View {
  METADATA_HEADER(MruSwitcherView, views::View)

 public:
  explicit MruSwitcherView(const std::vector<std::u16string>& titles) {
    auto* layout = SetLayoutManager(std::make_unique<views::BoxLayout>(
        views::BoxLayout::Orientation::kVertical, gfx::Insets(kPadding)));
    layout->set_cross_axis_alignment(
        views::BoxLayout::CrossAxisAlignment::kStretch);
    SetBackground(views::CreateRoundedRectBackground(
        ui::kColorDialogBackground, kCornerRadius));
    SetBorder(views::CreateRoundedRectBorder(1, kCornerRadius,
                                             ui::kColorSeparator));
    for (const std::u16string& title : titles) {
      auto* label = AddChildView(std::make_unique<views::Label>(title));
      label->SetHorizontalAlignment(gfx::ALIGN_LEFT);
      label->SetElideBehavior(gfx::ELIDE_TAIL);
      label->SetBorder(views::CreateEmptyBorder(gfx::Insets::VH(0, 12)));
      label->SetPreferredSize(gfx::Size(kOverlayWidth - 2 * kPadding,
                                        kRowHeight));
      rows_.push_back(label);
    }
  }

  void Select(size_t index) {
    for (size_t i = 0; i < rows_.size(); ++i) {
      rows_[i]->SetBackground(
          i == index ? views::CreateRoundedRectBackground(
                           ui::kColorMenuItemBackgroundSelected, 4.0f)
                     : nullptr);
    }
  }

 private:
  std::vector<raw_ptr<views::Label>> rows_;
};

BEGIN_METADATA(MruSwitcherView)
END_METADATA

std::vector<tabs::TabInterface*> GetMruTabs(BrowserWindowInterface* browser) {
  std::vector<std::pair<base::TimeTicks, tabs::TabInterface*>> ordered;
  for (tabs::TabInterface* tab : *browser->GetTabStripModel()) {
    // The active tab first, whatever its timestamp says.
    ordered.emplace_back(tab->IsActivated()
                             ? base::TimeTicks::Max()
                             : tab->GetContents()->GetLastActiveTimeTicks(),
                         tab);
  }
  std::ranges::stable_sort(ordered, std::ranges::greater(),
                           &std::pair<base::TimeTicks,
                                      tabs::TabInterface*>::first);
  std::vector<tabs::TabInterface*> tabs;
  for (const auto& [time, tab] : ordered) {
    tabs.push_back(tab);
  }
  return tabs;
}

bool CycleTabs(BrowserWindowInterface* browser,
               bool forward,
               bool from_keyboard) {
  return MruTabSwitcher::GetOrCreate(browser)->Cycle(forward, from_keyboard);
}

// static
MruTabSwitcher* MruTabSwitcher::GetOrCreate(BrowserWindowInterface* browser) {
  SwitcherMap& switchers = Switchers();
  auto it = switchers.find(browser);
  if (it == switchers.end()) {
    it = switchers
             .emplace(browser, std::unique_ptr<MruTabSwitcher>(
                                   new MruTabSwitcher(browser)))
             .first;
  }
  return it->second.get();
}

// static
MruTabSwitcher* MruTabSwitcher::Get(BrowserWindowInterface* browser) {
  auto it = Switchers().find(browser);
  return it == Switchers().end() ? nullptr : it->second.get();
}

MruTabSwitcher::MruTabSwitcher(BrowserWindowInterface* browser)
    : browser_(browser) {
  browser_did_close_subscription_ = browser->RegisterBrowserDidClose(
      base::BindRepeating([](BrowserWindowInterface* closed) {
        Switchers().erase(closed);
      }));
}

MruTabSwitcher::~MruTabSwitcher() = default;

bool MruTabSwitcher::Cycle(bool forward, bool from_keyboard) {
  if (!cycling()) {
    std::vector<tabs::TabInterface*> tabs = GetMruTabs(browser_);
    if (tabs.size() < 2) {
      return false;
    }
    for (tabs::TabInterface* tab : tabs) {
      tabs_.push_back(tab->GetHandle());
    }
    selected_ = 0;
  }

  const size_t count = tabs_.size();
  selected_ = forward ? (selected_ + 1) % count : (selected_ + count - 1) % count;

  if (!from_keyboard) {
    // Nothing to wait for: no Ctrl key is held.
    Commit();
    return true;
  }

  if (!event_monitor_) {
    BrowserView* view = BrowserView::GetBrowserViewForBrowser(browser_);
    if (!view || !view->GetWidget()) {
      Commit();
      return true;
    }
    // Sees the Ctrl release wherever focus is in the window, the page included.
    event_monitor_ = views::EventMonitor::CreateWindowMonitor(
        this, view->GetWidget()->GetNativeWindow(),
        {ui::EventType::kKeyReleased, ui::EventType::kKeyPressed,
         ui::EventType::kMousePressed});
    browser_widget_observation_.Observe(view->GetWidget());
    overlay_timer_.Start(FROM_HERE, kOverlayDelay,
                         base::BindOnce(&MruTabSwitcher::ShowOverlay,
                                        weak_factory_.GetWeakPtr()));
  }
  if (overlay_view_) {
    overlay_view_->Select(selected_);
  }
  return true;
}

void MruTabSwitcher::ShowOverlayNowForTesting() {
  overlay_timer_.Stop();
  ShowOverlay();
}

void MruTabSwitcher::ShowOverlay() {
  BrowserView* view = BrowserView::GetBrowserViewForBrowser(browser_);
  if (!cycling() || overlay_widget_ || !view || !view->GetWidget()) {
    return;
  }
  std::vector<std::u16string> titles;
  for (size_t i = 0; i < tabs_.size() && i < kMaxShown; ++i) {
    tabs::TabInterface* tab = tabs_[i].Get();
    titles.push_back(tab ? tab->GetContents()->GetTitle() : std::u16string());
  }
  auto contents = std::make_unique<MruSwitcherView>(titles);
  overlay_view_ = contents.get();
  overlay_view_->Select(selected_);

  const gfx::Size size = overlay_view_->GetPreferredSize();
  const gfx::Rect window = view->GetBoundsInScreen();
  gfx::Rect bounds(window.CenterPoint().x() - size.width() / 2,
                   window.y() + window.height() / 3 - size.height() / 2,
                   size.width(), size.height());

  views::Widget::InitParams params(
      views::Widget::InitParams::CLIENT_OWNS_WIDGET,
      views::Widget::InitParams::TYPE_POPUP);
  // Never takes focus, so the Ctrl release still reaches the browser window.
  params.activatable = views::Widget::InitParams::Activatable::kNo;
  params.parent = view->GetWidget()->GetNativeView();
  params.bounds = bounds;
  params.opacity = views::Widget::InitParams::WindowOpacity::kTranslucent;
  params.shadow_type = views::Widget::InitParams::ShadowType::kDrop;
  params.name = "BhahmaMruSwitcher";
  overlay_widget_ = std::make_unique<views::Widget>();
  overlay_widget_->Init(std::move(params));
  overlay_widget_->SetContentsView(std::move(contents));
  overlay_widget_->ShowInactive();
}

void MruTabSwitcher::Commit() {
  End(/*activate=*/true);
}

void MruTabSwitcher::Cancel() {
  End(/*activate=*/false);
}

void MruTabSwitcher::End(bool activate) {
  tabs::TabInterface* target = nullptr;
  if (activate && selected_ < tabs_.size()) {
    target = tabs_[selected_].Get();
  }
  tabs_.clear();
  selected_ = 0;
  overlay_timer_.Stop();
  event_monitor_.reset();
  browser_widget_observation_.Reset();
  overlay_view_ = nullptr;
  overlay_widget_.reset();

  if (target && !target->IsActivated()) {
    TabStripModel* model = browser_->GetTabStripModel();
    const int index = model->GetIndexOfTab(target);
    if (index != TabStripModel::kNoTab) {
      model->ActivateTabAt(index,
                           TabStripUserGestureDetails(
                               TabStripUserGestureDetails::GestureType::kKeyboard));
    }
  }
}

void MruTabSwitcher::OnEvent(const ui::Event& event) {
  if (!cycling()) {
    return;
  }
  if (event.type() == ui::EventType::kMousePressed) {
    Cancel();
    return;
  }
  const ui::KeyEvent* key = event.AsKeyEvent();
  if (key->type() == ui::EventType::kKeyReleased &&
      (key->key_code() == ui::VKEY_CONTROL ||
       key->key_code() == ui::VKEY_LCONTROL ||
       key->key_code() == ui::VKEY_RCONTROL)) {
    Commit();
  } else if (key->type() == ui::EventType::kKeyPressed &&
             key->key_code() == ui::VKEY_ESCAPE) {
    Cancel();
  }
}

void MruTabSwitcher::OnWidgetActivationChanged(views::Widget* widget,
                                               bool active) {
  // The Ctrl release will not reach a window that lost activation.
  if (!active) {
    Commit();
  }
}

}  // namespace bhahma::mru_tabs
