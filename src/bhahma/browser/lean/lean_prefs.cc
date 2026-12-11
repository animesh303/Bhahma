// Copyright 2026 The Bhahma Authors.

#include "bhahma/browser/lean/lean_prefs.h"

#include "base/logging.h"
#include "base/values.h"
#include "components/prefs/pref_registry_simple.h"
#include "components/prefs/pref_store.h"

namespace bhahma::lean {

void OverrideDefaultPrefs(PrefRegistrySimple* registry, Scope scope) {
  for (const LeanItem& item : GetLeanCatalog()) {
    if (item.kind != Kind::kPref || item.scope != scope) {
      continue;
    }
    const base::Value* current = nullptr;
    if (!registry->defaults()->GetValue(item.pref_name, &current)) {
      LOG(WARNING) << "Bhahma lean item " << item.id << ": pref "
                   << item.pref_name << " is not registered";
      continue;
    }
    base::Value value = item.value_type == ValueType::kBool
                            ? base::Value(item.default_value != 0)
                            : base::Value(item.default_value);
    if (value.type() != current->type()) {
      LOG(WARNING) << "Bhahma lean item " << item.id << ": pref "
                   << item.pref_name << " has an unexpected type";
      continue;
    }
    registry->SetDefaultPrefValue(item.pref_name, std::move(value));
  }
}

}  // namespace bhahma::lean
