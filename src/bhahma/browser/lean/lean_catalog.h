// Copyright 2026 The Bhahma Authors.
//
// The lean catalog: the single source of truth for Bhahma's resource-saving
// defaults (specs/02-lean-defaults). The same table drives the default pref
// overrides (LEAN-T2), the feature overrides (LEAN-T3), the browser tests that
// assert them, and later bhahma://performance (LEAN-T6).
//
// Pref names are spelled as strings rather than through upstream constants, so
// this target depends on as little of //chrome as possible. The LeanPrefs
// browser test fails loudly if a name stops matching a registered pref after a
// Chromium rebase.

#ifndef BHAHMA_BROWSER_LEAN_LEAN_CATALOG_H_
#define BHAHMA_BROWSER_LEAN_LEAN_CATALOG_H_

#include <string_view>
#include <vector>

#include "base/memory/raw_ptr.h"

namespace base {
struct Feature;
}

namespace bhahma::lean {

enum class Kind {
  kPref,
  kFeature,
};

// Which PrefService a pref lives in.
enum class Scope {
  kLocalState,
  kProfile,
};

enum class ValueType {
  kBool,
  kInt,
};

struct LeanItem {
  // Stable id, used by bhahma://performance and tests.
  const char* id = nullptr;
  // The LEAN/COMPAT requirement this item satisfies.
  const char* requirement = nullptr;
  // User-facing label and one-line cost note (LEAN-R9).
  const char* label = nullptr;
  const char* cost_note = nullptr;

  Kind kind = Kind::kPref;

  // kPref only.
  Scope scope = Scope::kProfile;
  const char* pref_name = nullptr;
  ValueType value_type = ValueType::kBool;
  // The Bhahma default. For kBool, 0 is false and 1 is true.
  int default_value = 0;
  // The values bhahma://performance writes when the item is switched on or
  // off. "On" means the feature the label names is active. For kBool these
  // are 1 and 0.
  int on_value = 1;
  int off_value = 0;
  // kInt prefs with a fixed set of values (shown as a drop-down rather than a
  // switch). Empty for on/off items.
  std::vector<int> choices;

  // kFeature only.
  raw_ptr<const base::Feature> feature = nullptr;
  bool feature_enabled = false;

  // True when a change only takes effect after a browser restart.
  bool restart_required = false;
};

// --bhahma-upstream-defaults: start with Chromium's own defaults (no lean
// pref defaults, no lean feature overrides, stored feature choices ignored).
// For measuring Bhahma against stock Chromium with one binary (LEAN-T9).
inline constexpr char kUpstreamDefaultsSwitch[] = "bhahma-upstream-defaults";
bool UseUpstreamDefaults();

// Every LEAN-controlled item, in display order.
const std::vector<LeanItem>& GetLeanCatalog();

// The item with this id, or nullptr.
const LeanItem* FindLeanItem(std::string_view id);

// Whether the item is on by default in Bhahma.
bool IsOnByDefault(const LeanItem& item);

}  // namespace bhahma::lean

#endif  // BHAHMA_BROWSER_LEAN_LEAN_CATALOG_H_
