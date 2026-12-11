// Copyright 2026 The Bhahma Authors.

#include "bhahma/browser/ui/webui/palette/palette_catalog.h"

#include <array>

#include "chrome/app/chrome_command_ids.h"

namespace bhahma::palette {
namespace {

constexpr auto kCommands = std::to_array<CommandEntry>({
    {IDC_NEW_TAB, u"New tab", u"open", true},
    {IDC_NEW_WINDOW, u"New window", u"open", true},
    {IDC_NEW_INCOGNITO_WINDOW, u"New incognito window", u"private", true},
    {IDC_RESTORE_TAB, u"Reopen closed tab", u"undo restore", true},
    {IDC_NEW_SPLIT_TAB, u"Split view", u"side by side", true},
    {IDC_CLOSE_TAB, u"Close tab", u"", false},
    {IDC_DUPLICATE_TAB, u"Duplicate tab", u"copy", false},
    {IDC_WINDOW_PIN_TAB, u"Pin or unpin tab", u"", false},
    {IDC_WINDOW_MUTE_SITE, u"Mute or unmute site", u"sound audio", false},
    {IDC_MOVE_TAB_TO_NEW_WINDOW, u"Move tab to new window", u"", false},
    {IDC_WINDOW_CLOSE_OTHER_TABS, u"Close other tabs", u"", false},
    {IDC_CREATE_NEW_TAB_GROUP, u"New tab group", u"space", false},
    {IDC_TOGGLE_VERTICAL_TABS, u"Switch between vertical and horizontal tabs",
     u"rail sidebar tab strip", false},
    {IDC_BOOKMARK_THIS_TAB, u"Bookmark this tab", u"star save", false},
    {IDC_BOOKMARK_ALL_TABS, u"Bookmark all tabs", u"", false},
    {IDC_SHOW_BOOKMARK_MANAGER, u"Bookmark manager", u"", false},
    {IDC_SHOW_BOOKMARK_BAR, u"Show or hide the bookmarks bar", u"", false},
    {IDC_SHOW_HISTORY, u"History", u"", true},
    {IDC_SHOW_DOWNLOADS, u"Downloads", u"", true},
    {IDC_MANAGE_EXTENSIONS, u"Extensions", u"add-ons plugins", false},
    {IDC_OPTIONS, u"Settings", u"preferences options", false},
    {IDC_CLEAR_BROWSING_DATA, u"Clear browsing data", u"cache cookies", false},
    {IDC_TASK_MANAGER_MAIN_MENU, u"Task manager", u"memory cpu processes",
     false},
    {IDC_DEV_TOOLS_TOGGLE, u"Developer tools", u"devtools inspect console",
     false},
    {IDC_VIEW_SOURCE, u"View page source", u"html", false},
    {IDC_RELOAD_BYPASSING_CACHE, u"Hard reload", u"refresh cache", false},
    {IDC_FIND, u"Find in page", u"search", false},
    {IDC_PRINT, u"Print", u"pdf", false},
    {IDC_SAVE_PAGE, u"Save page as", u"download", false},
    {IDC_QRCODE_GENERATOR, u"Create QR code for this page", u"share", false},
    {IDC_ZOOM_PLUS, u"Zoom in", u"larger", false},
    {IDC_ZOOM_MINUS, u"Zoom out", u"smaller", false},
    {IDC_ZOOM_NORMAL, u"Reset zoom", u"actual size", false},
    {IDC_FULLSCREEN, u"Full screen", u"", false},
    {IDC_ABOUT, u"About Bhahma", u"version update", false},
});

constexpr auto kSettings = std::to_array<SettingEntry>({
    {u"Settings: Appearance", "appearance", u"theme dark tabs vertical"},
    {u"Settings: Search engine", "search", u"default"},
    {u"Settings: Default browser", "defaultBrowser", u""},
    {u"Settings: On startup", "onStartup", u"restore pages"},
    {u"Settings: Privacy and security", "privacy", u"cookies permissions"},
    {u"Settings: Site settings", "content", u"permissions camera location"},
    {u"Settings: Cookies and site data", "cookies", u""},
    {u"Settings: Security", "security", u"safe browsing https"},
    {u"Settings: Passwords and autofill", "autofill", u"addresses payments"},
    {u"Settings: Performance", "performance", u"memory saver energy"},
    {u"Settings: Downloads", "downloads", u"location folder"},
    {u"Settings: Languages", "languages", u"spell check translate"},
    {u"Settings: Accessibility", "accessibility", u"captions"},
    {u"Settings: System", "system", u"proxy hardware acceleration"},
    {u"Settings: Reset settings", "reset", u""},
    {u"Settings: Import bookmarks and settings", "importData", u"chrome"},
});

}  // namespace

std::span<const CommandEntry> GetCommands() {
  return kCommands;
}

std::span<const SettingEntry> GetSettings() {
  return kSettings;
}

}  // namespace bhahma::palette
