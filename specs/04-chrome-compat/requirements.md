# 04 Chrome compatibility: requirements

Prefix `COMPAT`. Milestones M1 (branding) and M6 (import). Constraints: C3, C4.

### COMPAT-R1 Chrome Web Store extensions
The user SHALL be able to install, update and remove extensions from the Chrome Web Store exactly as in Chromium.
- AC1: Install and use uBlock Origin Lite, Bitwarden and React DevTools.
- AC2: Extension auto-update runs on its normal schedule.

### COMPAT-R2 Chrome Web Store themes
The user SHALL be able to install CWS themes, and they SHALL apply to upstream and Bhahma UI.
- AC1: Install two themes (one light, one dark). Both apply, and "Reset to default" works.

### COMPAT-R3 Manifest support parity
Bhahma SHALL support the same manifest versions and extension APIs as upstream Chromium at the pinned tag. It neither adds nor removes any.
- AC1: Upstream `browser_tests` subsets for the core extension APIs and themes pass unchanged (a selected list, see design). Exception: tests that expect upstream's new tab page URL (`chrome://new-tab-page/`) get Bhahma's local new tab page (`chrome://bhahma-ntp/`, NAV-R7); only that URL may differ.

### COMPAT-R4 Branding
The browser SHALL be branded "Bhahma": product name, icons, installer strings, the user-data directory `%LOCALAPPDATA%\Bhahma\User Data` and its own `bhahma://` about page. No Google or Chrome trademarks appear.
- AC1: A grep of the built `locales/en-US.pak` strings finds no "Google Chrome".
- AC2: The data dir is separate from Chrome's, so they can run side by side.

### COMPAT-R5 No broken Google-account UI
Sign-in, sync and other UI that needs Google API keys SHALL be hidden. There is no "missing API keys" infobar.
- AC1: A fresh profile shows no sign-in promo and no API-keys infobar.

### COMPAT-R6 Import from Chrome
WHEN the user chooses "Import from Google Chrome" THEN the browser SHALL import bookmarks, history, search engines and the list of installed extensions from a chosen Chrome profile. The extensions are offered for one-click reinstall from the CWS.
- AC1: An imported bookmark and history count matches the source, within dedup.
- AC2: The UI explains how to export passwords by CSV and import them. Direct import isn't possible because of Chrome's app-bound encryption.

### COMPAT-R7 Default browser and protocol handling
The browser SHALL be able to register as the Windows default browser for http, https, .html and .pdf.
- AC1: "Make default" opens Windows Settings for the Bhahma ProgID, and links open in Bhahma once it is set.
