# 03 Navigation UI: requirements

Prefix `NAV`. Milestone M2. Constraints: C3, C6.

### NAV-R1 Vertical tab rail
The browser SHALL offer a vertical tab rail on the left edge as the default tab layout.
- Collapsed, it is Chromium's 56 px icon rail. It expands to 240 px on hover or when pinned open.
- AC1: Tabs, pinned tabs, tab groups, drag-reorder, the context menu and the audio indicator all work in the rail.
- AC2: Switching to horizontal tabs in settings restores the upstream tab strip with no restart.

### NAV-R2 Spaces
Tab groups SHALL be presented as "Spaces" in the rail: collapsible sections with a name and a colour.
- AC1: Creating, renaming, recolouring and collapsing a Space maps 1:1 to upstream tab-group operations, so tab-group extensions keep working.

### NAV-R3 Compact single-row toolbar
WHILE the vertical rail is active the toolbar SHALL be a single row: back/forward/reload, the omnibox, the extensions menu and the profile menu. There is no separate tab strip row.
- AC1: The top chrome is the toolbar row alone, with no tab strip row. At 100% scale that is Chromium's toolbar height (49 px in 160.0.8195.19). Reaching 40 px needs a toolbar restyle and is not part of M2.

### NAV-R4 Focus mode
WHEN the user presses `Ctrl+Shift+F` THEN the browser SHALL hide the toolbar and the rail until the pointer touches the top or left edge, or a keyboard shortcut needs them.
- AC1: Toggling it is instant (no relayout jank over 1 frame budget). It applies to one window and lasts while that window is open; new windows start with it off. The hidden toolbar's keyboard shortcuts keep working.

### NAV-R5 Command palette
WHEN the user presses `Ctrl+K` THEN a command palette SHALL open within 100 ms. It fuzzy-searches open tabs, history, bookmarks, browser commands, settings pages and extension actions.
- AC1: Enter activates the top result, the arrow keys move through results, and Esc closes. While the user is typing in the location bar, Ctrl+K keeps Chromium's behaviour (search for the typed text).
- AC2: Results appear for a 3-character query within 50 ms on a 10,000-entry history.
- AC3: Providers are pluggable. AWS results (PAL spec) appear only with AWS mode on.

### NAV-R6 Split view
The browser SHALL support showing two tabs side by side in one window, on by default.
- AC1: Use the upstream split-view feature where the pinned tag has it. Otherwise this requirement is deferred and noted in CHANGELOG.

### NAV-R7 Instant local new tab page
The new tab page SHALL be a local WebUI showing shortcuts and recently closed tabs. It makes no network requests and has no third-party content.
- AC1: The NTP's first contentful paint is ≤ 100 ms on a warm start, and its netlog shows 0 requests.

### NAV-R8 MRU tab switching
WHERE "Ctrl+Tab cycles recent tabs" is enabled (on by default) Ctrl+Tab SHALL cycle tabs in most-recently-used order, with a lightweight switcher overlay.
- AC1: Ctrl+Tab then release returns to the previous tab.

### NAV-R9 Keyboard link hints (optional)
WHERE link hints are enabled (off by default) pressing `F` on a page with no focused input SHALL label every clickable element with a short key sequence that activates it.
- AC1: When off, no script is injected into any page.

### NAV-R10 Themes apply to new UI
All new UI surfaces SHALL use `ui::ColorProvider` colour IDs, so that Chrome Web Store themes and dark mode apply to them.
- AC1: Installing a CWS theme recolours the rail, palette and NTP.
