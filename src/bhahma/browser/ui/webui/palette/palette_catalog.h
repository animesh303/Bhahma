// Copyright 2026 The Bhahma Authors.
//
// The palette's static entries (NAV-R5): browser commands and settings pages.
// English only for now, like the rest of Bhahma's UI strings.

#ifndef BHAHMA_BROWSER_UI_WEBUI_PALETTE_PALETTE_CATALOG_H_
#define BHAHMA_BROWSER_UI_WEBUI_PALETTE_PALETTE_CATALOG_H_

#include <span>

namespace bhahma::palette {

struct CommandEntry {
  // A chrome/app/chrome_command_ids.h id, run with chrome::ExecuteCommand().
  int command_id;
  const char16_t* label;
  // Extra words the fuzzy matcher also tries, space separated. May be empty.
  const char16_t* keywords;
  // Shown for an empty query.
  bool common;
};

struct SettingEntry {
  const char16_t* label;
  // chrome://settings/<sub_page>; empty for the settings home page.
  const char* sub_page;
  const char16_t* keywords;
};

std::span<const CommandEntry> GetCommands();
std::span<const SettingEntry> GetSettings();

}  // namespace bhahma::palette

#endif  // BHAHMA_BROWSER_UI_WEBUI_PALETTE_PALETTE_CATALOG_H_
