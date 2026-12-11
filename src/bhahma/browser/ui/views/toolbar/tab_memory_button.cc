// Copyright 2026 The Bhahma Authors.

#include "bhahma/browser/ui/views/toolbar/tab_memory_button.h"

#include <optional>
#include <string>

#include "base/functional/bind.h"
#include "base/strings/strcat.h"
#include "bhahma/browser/lean/lean_prefs.h"
#include "bhahma/components/url/bhahma_scheme.h"
#include "chrome/app/vector_icons/vector_icons.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/performance_controls/tab_resource_usage_collector.h"
#include "chrome/browser/ui/performance_controls/tab_resource_usage_tab_helper.h"
#include "components/prefs/pref_service.h"
#include "components/tabs/public/tab_interface.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/base/mojom/window_open_disposition.mojom.h"
#include "ui/base/text/bytes_formatting.h"
#include "ui/views/accessibility/view_accessibility.h"
#include "ui/views/view_class_properties.h"
#include "url/gurl.h"

namespace bhahma {

DEFINE_ELEMENT_IDENTIFIER_VALUE(kTabMemoryButtonElementId);

TabMemoryButton::TabMemoryButton(BrowserWindowInterface* browser)
    : ToolbarButton(base::BindRepeating(&TabMemoryButton::OnClicked,
                                        base::Unretained(this))),
      browser_(browser) {
  SetVectorIcon(kSpeedIcon);
  SetTooltipText(u"Memory used by this tab. Open performance settings.");
  SetProperty(views::kElementIdentifierKey, kTabMemoryButtonElementId);
  SetVisible(false);

  pref_registrar_.Init(browser_->GetProfile()->GetPrefs());
  pref_registrar_.Add(lean::kShowTabMemoryPref,
                      base::BindRepeating(&TabMemoryButton::OnPrefChanged,
                                          base::Unretained(this)));
  OnPrefChanged();
}

TabMemoryButton::~TabMemoryButton() = default;

void TabMemoryButton::OnPrefChanged() {
  if (!pref_registrar_.prefs()->GetBoolean(lean::kShowTabMemoryPref)) {
    active_tab_subscription_ = {};
    usage_subscription_ = {};
    SetVisible(false);
    return;
  }
  if (!active_tab_subscription_) {
    active_tab_subscription_ = browser_->RegisterActiveTabDidChange(
        base::BindRepeating([](TabMemoryButton* button,
                               BrowserWindowInterface*) {
          button->WatchActiveTab();
        }, base::Unretained(this)));
  }
  WatchActiveTab();
}

void TabMemoryButton::WatchActiveTab() {
  usage_subscription_ = {};
  tabs::TabInterface* tab = browser_->GetActiveTabInterface();
  TabResourceUsageTabHelper* helper =
      tab ? TabResourceUsageTabHelper::From(tab) : nullptr;
  if (!helper) {
    SetVisible(false);
    return;
  }
  usage_subscription_ = helper->AddResourceUsageChangeCallback(
      base::BindRepeating(&TabMemoryButton::OnResourceUsageChanged,
                          base::Unretained(this)));
  base::ByteSize usage = helper->GetMemoryUsage();
  if (usage.is_zero()) {
    // Not sampled yet (a tab opened since the last refresh): ask once now
    // rather than waiting up to the collector's 2-minute interval.
    TabResourceUsageCollector::Get()->ImmediatelyRefreshMetrics(
        tab->GetContents());
  }
  ShowUsage(usage);
}

void TabMemoryButton::OnResourceUsageChanged(
    scoped_refptr<const TabResourceUsage> usage) {
  ShowUsage(usage->memory_usage());
}

void TabMemoryButton::ShowUsage(base::ByteSize usage) {
  if (usage.is_zero()) {
    SetVisible(false);
    return;
  }
  std::u16string text = ui::FormatBytes(usage);
  SetHighlight(text, std::nullopt);
  GetViewAccessibility().SetName(base::StrCat({u"Tab memory: ", text}));
  SetVisible(true);
}

void TabMemoryButton::OnClicked() {
  browser_->OpenGURL(GURL(kPerformanceURL),
                     ui::mojom::WindowOpenDisposition::kNewForegroundTab);
}

BEGIN_METADATA(TabMemoryButton)
END_METADATA

}  // namespace bhahma
