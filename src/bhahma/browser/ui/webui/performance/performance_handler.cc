// Copyright 2026 The Bhahma Authors.

#include "bhahma/browser/ui/webui/performance/performance_handler.h"

#include <algorithm>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/command_line.h"
#include "base/feature_list.h"
#include "base/no_destructor.h"
#include "base/strings/string_split.h"
#include "bhahma/browser/lean/lean_catalog.h"
#include "bhahma/browser/lean/lean_prefs.h"
#include "chrome/browser/lifetime/application_lifetime.h"
#include "components/prefs/pref_service.h"

namespace bhahma {

namespace {

using lean::Kind;
using lean::LeanItem;
using lean::Scope;
using lean::ValueType;

// Whether each restart-required item was on when this browser process
// started, recorded the first time the page sees the item. An item whose
// chosen state differs from this needs a restart.
std::map<std::string, bool>& StartupStates() {
  static base::NoDestructor<std::map<std::string, bool>> states;
  return *states;
}

// True if `name` appears in a --enable-features / --disable-features style
// list ("Foo,Bar<Trial,*Baz:param/value").
bool FeatureListContains(std::string_view list, std::string_view name) {
  for (std::string_view entry : base::SplitStringPiece(
           list, ",", base::TRIM_WHITESPACE, base::SPLIT_WANT_NONEMPTY)) {
    if (entry.starts_with('*')) {
      entry.remove_prefix(1);
    }
    entry = entry.substr(0, entry.find_first_of("<:"));
    if (entry == name) {
      return true;
    }
  }
  return false;
}

}  // namespace

PerformanceHandler::PerformanceHandler(
    PrefService* profile_prefs,
    PrefService* local_state,
    mojo::PendingReceiver<performance::mojom::PageHandler> receiver)
    : profile_prefs_(profile_prefs),
      local_state_(local_state),
      receiver_(this, std::move(receiver)) {}

PerformanceHandler::~PerformanceHandler() = default;

void PerformanceHandler::GetItems(GetItemsCallback callback) {
  std::move(callback).Run(ListItems());
}

void PerformanceHandler::SetItem(const std::string& id,
                                 bool on,
                                 SetItemCallback callback) {
  ApplyItem(id, on);
  std::move(callback).Run(ListItems());
}

void PerformanceHandler::SetChoice(const std::string& id,
                                   int32_t value,
                                   SetChoiceCallback callback) {
  ApplyChoice(id, value);
  std::move(callback).Run(ListItems());
}

void PerformanceHandler::ResetAll(ResetAllCallback callback) {
  for (const LeanItem& item : lean::GetLeanCatalog()) {
    ResetItem(item);
  }
  std::move(callback).Run(ListItems());
}

void PerformanceHandler::Restart() {
  chrome::AttemptRestart();
}

std::vector<performance::mojom::ItemPtr> PerformanceHandler::ListItems() {
  std::vector<performance::mojom::ItemPtr> items;
  for (const LeanItem& item : lean::GetLeanCatalog()) {
    items.push_back(MakeItem(item));
  }
  return items;
}

performance::mojom::ItemPtr PerformanceHandler::MakeItem(
    const LeanItem& item) {
  RememberStartupState(item);
  bool is_choice = !item.choices.empty();
  return performance::mojom::Item::New(
      item.id, item.label, item.cost_note, is_choice || IsOn(item),
      lean::IsOnByDefault(item), item.restart_required,
      IsPendingRestart(item), IsManaged(item),
      IsOverriddenOnCommandLine(item),
      std::vector<int32_t>(item.choices.begin(), item.choices.end()),
      is_choice ? GetPrefs(item)->GetInteger(item.pref_name) : 0);
}

bool PerformanceHandler::ApplyChoice(const std::string& id, int value) {
  const LeanItem* item = lean::FindLeanItem(id);
  if (!item || item->choices.empty() || IsManaged(*item) ||
      !std::ranges::contains(item->choices, value)) {
    return false;
  }
  PrefService* prefs = GetPrefs(*item);
  if (value == item->default_value) {
    prefs->ClearPref(item->pref_name);
  } else {
    prefs->SetInteger(item->pref_name, value);
  }
  return true;
}

bool PerformanceHandler::ApplyItem(const std::string& id, bool on) {
  const LeanItem* item = lean::FindLeanItem(id);
  if (!item || !item->choices.empty() || IsManaged(*item) ||
      IsOverriddenOnCommandLine(*item)) {
    return false;
  }
  RememberStartupState(*item);
  if (item->kind == Kind::kFeature) {
    // Storing the default as an explicit choice would pin it across future
    // changes to the catalog, so clear it instead.
    lean::SetFeatureChoice(
        *local_state_, *item,
        on == item->feature_enabled ? std::nullopt : std::optional<bool>(on));
    return true;
  }
  PrefService* prefs = GetPrefs(*item);
  int value = on ? item->on_value : item->off_value;
  if (value == item->default_value) {
    prefs->ClearPref(item->pref_name);
  } else if (item->value_type == ValueType::kBool) {
    prefs->SetBoolean(item->pref_name, value != 0);
  } else {
    prefs->SetInteger(item->pref_name, value);
  }
  return true;
}

void PerformanceHandler::ResetItem(const LeanItem& item) {
  if (IsManaged(item) || IsOverriddenOnCommandLine(item)) {
    return;
  }
  RememberStartupState(item);
  if (item.kind == Kind::kFeature) {
    lean::SetFeatureChoice(*local_state_, item, std::nullopt);
  } else {
    GetPrefs(item)->ClearPref(item.pref_name);
  }
}

PrefService* PerformanceHandler::GetPrefs(const LeanItem& item) {
  if (item.kind == Kind::kFeature || item.scope == Scope::kLocalState) {
    return local_state_;
  }
  return profile_prefs_;
}

bool PerformanceHandler::IsOn(const LeanItem& item) {
  if (item.kind == Kind::kFeature) {
    if (IsOverriddenOnCommandLine(item)) {
      return base::FeatureList::IsEnabled(*item.feature);
    }
    return lean::GetFeatureChoice(*local_state_, item)
        .value_or(item.feature_enabled);
  }
  PrefService* prefs = GetPrefs(item);
  int value = item.value_type == ValueType::kBool
                  ? prefs->GetBoolean(item.pref_name)
                  : prefs->GetInteger(item.pref_name);
  // Any value other than the "off" one counts as on (for example the
  // "extended" preloading level).
  return value != item.off_value;
}

bool PerformanceHandler::IsManaged(const LeanItem& item) {
  if (item.kind == Kind::kFeature) {
    return false;
  }
  const PrefService::Preference* pref =
      GetPrefs(item)->FindPreference(item.pref_name);
  return !pref || !pref->IsUserModifiable();
}

bool PerformanceHandler::IsOverriddenOnCommandLine(const LeanItem& item) {
  if (item.kind != Kind::kFeature) {
    return false;
  }
  // chrome://flags is applied as these switches too.
  const base::CommandLine& command_line =
      *base::CommandLine::ForCurrentProcess();
  for (const char* key : {"enable-features", "disable-features"}) {
    if (FeatureListContains(command_line.GetSwitchValueASCII(key),
                            item.feature->name)) {
      return true;
    }
  }
  return false;
}

void PerformanceHandler::RememberStartupState(const LeanItem& item) {
  if (!item.restart_required) {
    return;
  }
  bool on = item.kind == Kind::kFeature
                ? base::FeatureList::IsEnabled(*item.feature)
                : IsOn(item);
  StartupStates().try_emplace(item.id, on);
}

bool PerformanceHandler::IsPendingRestart(const LeanItem& item) {
  if (!item.restart_required) {
    return false;
  }
  auto it = StartupStates().find(item.id);
  return it != StartupStates().end() && it->second != IsOn(item);
}

}  // namespace bhahma
