# 03 Navigation UI: design

Requirements: NAV-R1 to NAV-R10.

## Vertical rail (R1–R3)
Superseded by the spike result below: upstream vertical tabs are used. The original plan is kept for reference.
- Recent Chromium tags have an upstream vertical-tabs effort. **First check the pinned tag.** If upstream vertical tabs exist behind a feature flag, enable it and restyle (lowest patch cost). Otherwise build our own:
- `src/bhahma/browser/ui/views/tabs/vertical_tab_rail_view.{h,cc}`
  - It observes `TabStripModel` as a `TabStripModelObserver` and renders one `VerticalTabView` per tab.
  - Groups map to `TabGroupModel` and are shown as `SpaceHeaderView`.
  - Drag-reorder calls `TabStripModel::MoveWebContentsAt`.
  - It keeps no model state of its own, so extensions and session restore are unaffected.
- **Hook** (`0010-ui-vertical-rail-slot.patch`): `BrowserView` lays out the rail as a left child, and hides `TabStripRegionView` when the `bhahma.tabs.vertical` pref is true. `BrowserNonClientFrameView` collapses the tab strip row, which gives R3.
- The context menu reuses `TabMenuModel`, so its items match upstream.

## Spike result (NAV-T1, 2026-12-11, tag 160.0.8195.19)
- **Vertical tabs ship upstream** with no feature flag. The profile pref `vertical_tabs.enabled` (default false) switches the window to `chrome/browser/ui/views/tabs/vertical/`, with `vertical_tabs.collapsed_state`, `vertical_tabs.expand_on_hover` (default true) and `vertical_tabs.uncollapsed_width` (default 240 px). The collapsed rail is 56 px (`kVerticalTabStripCollapsedWidth`), not 48. Tab groups, pinned tabs, drag, the tab context menu and the settings toggle are all upstream.
- **Split view ships upstream** and is always on in normal windows (`IDC_NEW_SPLIT_TAB`, `split_tabs::SplitTabLayout`).
- **Decision:** no Bhahma rail view and no BrowserView patch. `//bhahma/browser/nav` sets `vertical_tabs.enabled` and `vertical_tabs.collapsed_state` to true by default, through the profile-pref hook (patch 0002), skipped under `--bhahma-upstream-defaults`. NAV-T2 and NAV-T3 become verifying upstream behaviour; NAV-T7 needs no code. The 48 px figure in NAV-R1 changes to upstream's 56 px.

## Focus mode (R4)
- The `bhahma::FocusModeController` is per `Browser`. It toggles the visibility of the toolbar and the rail, and adds edge hot-zones as `views::View` overlays 4 px wide.
- A new `IDC_BHAHMA_FOCUS_MODE` command is added in `bhahma_command_ids.h`. It is hooked into `BrowserCommandController` and the accelerator table (`0011-ui-commands.patch`).

### As built (2026-12-12)
- **Hiding.** Patch 0014 adds a Focus mode flag to `WindowFeatureController`. While it is set, a normal window does not support the tab strip, toolbar or location bar features, exactly as in fullscreen. `BrowserView` then lays out as it does in fullscreen, after `ToolbarSizeChanged()` and `BrowserFrameView::OnFullscreenStateChanged()`. No view is removed or re-created, so toggling is one relayout.
- **Commands stay on.** `BrowserCommandController::IsShowingMainUI()` and `IsShowingLocationBar()` ask `SupportsWindowFeatureIgnoringFocusMode()`, so Ctrl+L, Ctrl+K, Ctrl+T and the rest still work while the toolbar is hidden.
- **Command.** `IDC_BHAHMA_FOCUS_MODE` (39091) on Ctrl+Shift+F, in patch 0012 next to the palette command. It is enabled for normal windows that are not fullscreen.
- **Reveal.** No overlay views: a `views::EventMonitor` on the window watches mouse moves. The pointer within 4 px of the window's top or left edge reveals the toolbar and rail. Once revealed, they hide again when the pointer is more than 24 px outside the toolbar and rail and keyboard focus is not in them. A `FocusChangeListener` reveals them when focus enters the toolbar or rail (Ctrl+L, Alt+Shift+T, F6).
- **Scope.** The state is per window and kept only while the window is open. It is not a pref, so a new window or a restart starts with Focus mode off.

## Command palette (R5)
- A WebUI bubble (`chrome://bhahma-palette`) is hosted in a `WebUIBubbleDialogView` anchored to the top centre. It is pre-warmed only after first use, so it costs nothing until it is used.
- The Mojo interface `bhahma.mojom.PaletteHandler { Query(string) => array<Result>; Activate(id) }`.
- C++ `PaletteProvider` interface:
  - `TabsProvider` (TabStripModel across windows)
  - `HistoryProvider` (`HistoryService::QueryHistory`, max 50)
  - `BookmarksProvider` (`BookmarkModel::GetBookmarksMatching`)
  - `CommandsProvider` (a static table of IDC commands with labels)
  - `SettingsProvider` (a static list of settings sub-pages)
  - `ExtensionActionsProvider` (`ExtensionActionManager`)
  - `AwsProvider` (from the PAL spec, registered only if AWS mode is on)
- Ranking is a fuzzy score (subsequence plus prefix bonus) multiplied by a type weight and a recency bonus. The scoring code lives in `src/bhahma/components/palette/fuzzy_match.{h,cc}` and is unit-tested.
- `Ctrl+K` is bound through the accelerator table. When focus is in the omnibox, Ctrl+K keeps its upstream behaviour (search).

### Palette as built (NAV-T6, 2026-12-12)
- `PaletteController` (//bhahma/browser/ui/views/palette), one per window, holds a `WebUIBubbleManager` for `chrome://bhahma-palette` (a `TopChromeWebUIController`). The bubble hangs from the top centre of the window, below the toolbar. The page is created on the first Ctrl+K and kept, so later opens reuse it.
- Command `IDC_BHAHMA_COMMAND_PALETTE` (39090; Bhahma's range is 39090-39099) is bound to Ctrl+K (patch 0012). While the user is typing in the location bar, Ctrl+K keeps Chromium's search behaviour; a location bar that merely has focus, as on a new tab, does not count. Ctrl+E keeps focus-search.
- Providers live in `PaletteHandler`: open tabs of the profile (most recently used first; an empty query leaves out the current tab), commands and settings pages from `palette_catalog.cc`, bookmarks, and history. History (last 90 days, up to 10,000 entries, duplicates removed) is loaded when the palette opens and matched locally; it reloads in the background on each open.
- Ranking: fuzzy score on the title, or on the URL or keywords at a small penalty, plus a kind bonus (tab 40, command 30, bookmark 20, setting 15, history 0). Ties keep provider order. At most 50 results.
- `Activate()` accepts only ids it can resolve: tab handles of the same profile, command ids in the catalog, settings sub-pages in the catalog, and http(s) or file URLs.
- Not yet: the extension-actions provider, and the AWS provider (PAL-T6).

## Split view (R6)
Enable the upstream side-by-side or split-view feature through the LEAN feature-override list (`OVERRIDE_ENABLE`). No custom code.

## NTP (R7)
- As built (NAV-T8, 2026-12-12): hook patch 0013 makes `search::NewTabURLDetails::ForProfile` return `chrome://bhahma-ntp/` for regular profiles, whatever the search engine; the location bar keeps showing the new tab page. Patch 0008 registers the WebUI. `--bhahma-upstream-defaults` keeps Chromium's NTP.
- The page is plain TypeScript (no Lit): up to 8 shortcuts from TopSites (local history) and up to 5 recently closed tabs, windows or groups from `TabRestoreService`, restored into the window on click. Favicons come from `chrome://favicon2` with `allowGoogleServerFallback=0`. Colours come from `chrome://theme/colors.css` (NAV-R10).
- There is no OneGoogleBar, no doodle, no search box and no remote iframe. Search is the location bar's.
- The location bar itself prefetched search suggestions on every new tab (www.google.com/complete/s). The lean catalog now has search suggestions (`search.suggest_enabled`) off by default (LEAN-R11), which stops it.
- An extension that overrides the NTP still wins, which is standard `chrome_url_overrides` behaviour.

## MRU switching (R8)
`bhahma::MruTabTracker` keeps an activation-order list per Browser. Ctrl+Tab is intercepted only when the pref is on, and a `views` overlay lists the top 8.

### As built (NAV-T9, 2026-12-12)
- Chromium 160 already has `browser.ctrl_tab_mru` (off upstream) and orders tabs by last-active time, but its own MRU only toggles between two tabs. Bhahma turns the pref on by default (//bhahma/browser/nav) and replaces the cycling inside upstream's `IsCtrlTabMruEnabled` branch (patch 0012) with `bhahma::mru_tabs::CycleTabs`. There is no separate tracker: the order comes from `GetLastActiveTimeTicks`.
- From the keyboard, a snapshot is taken on the first Ctrl+Tab. Each further Tab moves the selection, and a non-activatable popup lists the tabs after 150 ms. Releasing Ctrl commits; Esc or a mouse press cancels. A quick Ctrl+Tab goes to the previous tab with no overlay. With the setting off, upstream strip order applies.

## Link hints (R9)
A small content script is shipped inside the component extension from the PAL design. Its `content_scripts` are registered dynamically through `chrome.scripting.registerContentScripts` only when the pref is on.

### As built (NAV-T10, 2026-12-12)
Link hints is its own component extension (`link_hints`) with a static content script. The extension is loaded only while `bhahma.nav.link_hints` is on (default off, listed on bhahma://performance), so nothing runs on any page by default. F with no modifiers, outside text fields, labels the visible clickable elements with home-row letter labels of equal length. Typing a label clicks the element (Shift opens links in a new tab). Esc, scrolling or any other key cancels. Hints sit in a shadow-root overlay.

## Theming (R10)
The new colour IDs (`kColorBhahmaRail*`, `kColorBhahmaPalette*`) are added through a mixer in `src/bhahma/browser/ui/color/bhahma_color_mixer.cc`. Each is derived from upstream theme colours, so that CWS themes flow through. WebUI uses `chrome://theme/colors.css`.

## As built: themes (2026-12-12)
No Bhahma colour mixer was added. The native views (MRU switcher, account chip, side panel entry) use upstream `ui::kColor*` IDs, and every Bhahma WebUI page loads `chrome://theme/colors.css?sets=ui,chrome` (the controller adds a `ThemeSource`) and maps its own variables onto `--color-sys-*`, keeping the old values as fallbacks. Container band colours, the prod/staging tint and warning/danger colours stay fixed, because they identify the account or the risk. `ThemedPagesBrowserTest` checks that the pages recolour under an autogenerated theme.
- Theme images: the local NTP shows `IDR_THEME_NTP_BACKGROUND` from `chrome://theme` with the theme's tiling and alignment (passed as page strings by `NtpUI`). A theme's frame image (`theme_frame`) is painted by upstream behind the vertical tab rail; with no horizontal tab strip, that is the only place it shows.
