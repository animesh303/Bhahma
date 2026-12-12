// Copyright 2026 The Bhahma Authors.

#include "bhahma/browser/ui/views/side_panel/aws_side_panel.h"

#include <map>
#include <utility>

#include "base/functional/bind.h"
#include "base/functional/callback_helpers.h"
#include "base/no_destructor.h"
#include "bhahma/browser/aws/aws_mode.h"
#include "bhahma/browser/ui/webui/aws_panel/aws_panel_ui.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/actions/chrome_action_id.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/side_panel/side_panel_action_callback.h"
#include "base/memory/weak_ptr.h"
#include "base/task/sequenced_task_runner.h"
#include "chrome/browser/ui/side_panel/side_panel_entry.h"
#include "chrome/browser/ui/side_panel/side_panel_entry_observer.h"
#include "chrome/browser/ui/side_panel/side_panel_entry_scope.h"
#include "chrome/browser/ui/side_panel/side_panel_registry.h"
#include "chrome/browser/ui/side_panel/side_panel_ui.h"
#include "chrome/browser/ui/views/side_panel/side_panel_web_ui_view.h"
#include "chrome/browser/ui/webui/top_chrome/webui_contents_wrapper.h"
#include "chrome/grit/generated_resources.h"
#include "components/prefs/pref_change_registrar.h"
#include "components/prefs/pref_service.h"
#include "components/vector_icons/vector_icons.h"
#include "ui/actions/actions.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/base/models/image_model.h"
#include "ui/color/color_id.h"
#include "url/gurl.h"

using SidePanelWebUIViewT_AwsPanelUI = SidePanelWebUIViewT<bhahma::AwsPanelUI>;
BEGIN_TEMPLATE_METADATA(SidePanelWebUIViewT_AwsPanelUI, SidePanelWebUIViewT)
END_METADATA

namespace bhahma::aws_panel {
namespace {

SidePanelEntry::Key EntryKey() {
  return SidePanelEntry::Key(SidePanelEntry::Id::kBhahmaAws);
}

std::unique_ptr<views::View> CreatePanelView(Profile* profile,
                                             SidePanelEntryScope& scope) {
  // The task manager label is Chromium's "Side panel" string; Bhahma has no
  // string resources of its own.
  return std::make_unique<SidePanelWebUIViewT<AwsPanelUI>>(
      scope, base::RepeatingClosure(), base::RepeatingClosure(),
      std::make_unique<WebUIContentsWrapperT<AwsPanelUI>>(
          GURL(kAwsPanelURL), profile, IDS_READING_MODE_SIDE_PANEL_LABEL,
          /*esc_closes_ui=*/false));
}

class AwsSidePanelCoordinator : public SidePanelEntryObserver {
 public:
  explicit AwsSidePanelCoordinator(BrowserWindowInterface* window)
      : window_(window) {
    Profile* profile = window->GetProfile();
    pref_change_.Init(profile->GetPrefs());
    pref_change_.Add(aws::kAwsModeEnabledPref,
                     base::BindRepeating(&AwsSidePanelCoordinator::Update,
                                         base::Unretained(this)));
    Update();
  }
  AwsSidePanelCoordinator(const AwsSidePanelCoordinator&) = delete;
  AwsSidePanelCoordinator& operator=(const AwsSidePanelCoordinator&) = delete;
  ~AwsSidePanelCoordinator() override {
    pref_change_.RemoveAll();
    SetRegistered(false);
  }

  // SidePanelEntryObserver: the side panel keeps a hidden entry's view for
  // reuse; the AWS panel's is dropped instead, which destroys the WebUI and
  // kills its processes (PANEL-R1 AC2). Later, because the view may still be
  // on its way out of the panel.
  void OnEntryHidden(SidePanelEntry* entry) override {
    base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
        FROM_HERE, base::BindOnce(&AwsSidePanelCoordinator::DropCachedView,
                                  weak_factory_.GetWeakPtr()));
  }

  bool registered() const { return registered_; }

 private:
  void Update() {
    SetRegistered(aws::IsAwsModeEnabled(*window_->GetProfile()->GetPrefs()));
  }

  void SetRegistered(bool on) {
    if (on == registered_) {
      return;
    }
    SidePanelRegistry* registry = SidePanelRegistry::From(window_);
    if (!registry) {
      return;
    }
    if (on) {
      auto entry = std::make_unique<SidePanelEntry>(
          EntryKey(),
          base::BindRepeating(&CreatePanelView, window_->GetProfile()),
          /*default_content_width_callback=*/base::NullCallback());
      entry->AddObserver(this);
      registered_ = registry->Register(std::move(entry));
      return;
    }
    // Closing the panel first destroys the WebUI and its processes.
    if (SidePanelUI* ui = SidePanelUI::From(window_);
        ui && ui->IsSidePanelEntryShowing(EntryKey())) {
      ui->Close(SidePanelEntryHideReason::kSidePanelClosed,
                /*suppress_animations=*/true);
    }
    if (SidePanelEntry* entry = registry->GetEntryForKey(EntryKey())) {
      entry->RemoveObserver(this);
    }
    registry->Deregister(EntryKey());
    registered_ = false;
  }

  void DropCachedView() {
    SidePanelRegistry* registry = SidePanelRegistry::From(window_);
    SidePanelEntry* entry =
        registry ? registry->GetEntryForKey(EntryKey()) : nullptr;
    SidePanelUI* ui = SidePanelUI::From(window_);
    if (entry && ui && !ui->IsSidePanelEntryShowing(EntryKey())) {
      entry->ClearCachedView();
    }
  }

  const raw_ptr<BrowserWindowInterface> window_;
  PrefChangeRegistrar pref_change_;
  bool registered_ = false;
  base::WeakPtrFactory<AwsSidePanelCoordinator> weak_factory_{this};
};

std::map<BrowserWindowInterface*, std::unique_ptr<AwsSidePanelCoordinator>>&
Coordinators() {
  static base::NoDestructor<std::map<BrowserWindowInterface*,
                                     std::unique_ptr<AwsSidePanelCoordinator>>>
      coordinators;
  return *coordinators;
}

}  // namespace

void CreateAwsSidePanelCoordinator(BrowserWindowInterface* window) {
  Coordinators()[window] = std::make_unique<AwsSidePanelCoordinator>(window);
}

void DestroyAwsSidePanelCoordinator(BrowserWindowInterface* window) {
  Coordinators().erase(window);
}

std::unique_ptr<actions::ActionItem> CreateAwsSidePanelAction(
    BrowserWindowInterface* window) {
  return actions::ActionItem::Builder(
             CreateToggleSidePanelActionCallback(EntryKey(), window))
      .SetActionId(kActionSidePanelShowBhahmaAws)
      .SetText(u"AWS")
      .SetTooltipText(u"AWS tools: Logs, CLI and Cost")
      .SetImage(ui::ImageModel::FromVectorIcon(vector_icons::kCodeIcon,
                                               ui::kColorIcon))
      .SetProperty(actions::kActionItemPinnableKey,
                   std::underlying_type_t<actions::ActionPinnableState>(
                       actions::ActionPinnableState::kNotPinnable))
      .Build();
}

bool IsAwsSidePanelAvailable(BrowserWindowInterface* window) {
  auto it = Coordinators().find(window);
  return it != Coordinators().end() && it->second->registered();
}

bool ToggleAwsSidePanel(BrowserWindowInterface* window) {
  SidePanelUI* ui = window ? SidePanelUI::From(window) : nullptr;
  if (!ui || !IsAwsSidePanelAvailable(window)) {
    return false;
  }
  ui->Toggle(EntryKey(), SidePanelOpenTrigger::kAppMenu);
  return true;
}

}  // namespace bhahma::aws_panel
