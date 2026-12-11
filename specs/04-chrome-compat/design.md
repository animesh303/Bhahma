# 04 Chrome compatibility: design

Requirements: COMPAT-R1 to COMPAT-R7.

## Principle
Compatibility comes from **not touching** the extension and theme stacks (constraint C3). The work here is branding, hiding key-dependent UI, and import.

## Extensions and themes (R1–R3)
- No code. Unbranded Chromium can already install from the CWS: the "Add to Chrome" button works because CWS checks the Chromium UA.
- The verification test suite runs selected upstream suites on our build:
  - `extensions_browsertests --gtest_filter=*Runtime*:*Storage*:*Tabs*:*Scripting*:*DeclarativeNetRequest*`
  - `browser_tests --gtest_filter=*ThemeService*`

## Branding (R4)
- `src/bhahma/app/theme/` holds the `BRANDING` file (COMPANY_FULLNAME, PRODUCT_FULLNAME=Bhahma, PRODUCT_SHORTNAME, COPYRIGHT and so on), the icons (`product_logo_*.png`, `chromium.ico` → `bhahma.ico`) and the string overrides.
- **Hook** (`0020-branding.patch`): `chrome/app/theme/chromium/BRANDING` and `chrome/app/chromium_strings.grd` point to the Bhahma resources. `install_static` constants set the app GUID, `kProductPathName = L"Bhahma"` and the ProgID prefix `BhahmaHTML`.
- The `bhahma://about` alias is covered in the LEAN design note on `bhahma://`.

## Hide key-dependent UI (R5)
- Browser sign-in: the LEAN catalog sets `signin.allowed_on_next_startup` to false. Chromium copies it into `signin.allowed` at startup.
- The API-keys infobar: `0004-startup-hide-api-keys-infobar.patch` guards the `!google_apis::HasAPIKeyConfigured()` branch in `chrome/browser/ui/startup/infobar_utils.cc` with `bhahma::compat::ShouldShowMissingGoogleApiKeysInfoBar()` (always false). This covers both the legacy infobar path and the centralized `BrowserInfoBarManager` path. Patches are numbered in series order, not by area.

## Import from Chrome (R6)
- Chromium's importer (`chrome/utility/importer/`) has no Chrome-to-Chrome source. Add a `bhahma::ChromeProfileImporter` in `src/bhahma/browser/importer/` that works without the utility-process importer:
  - Bookmarks: parse `Bookmarks` JSON and insert through `BookmarkModel`.
  - History: copy `History` SQLite to a temporary file, read the `urls` and `visits` tables with `sql::Database`, and add them through `HistoryService::AddPagesWithDetails`.
  - Search engines: read `Web Data` → `keywords` → `TemplateURLService`.
  - Extensions: list `Extensions/<id>` folder names and show a WebUI list with "Install from Web Store" buttons. Each button opens the CWS detail page. There is no silent install.
- The import dialog hook adds the source entry (`0022-import-chrome-source.patch`).

## Default browser (R7)
Supported by upstream `shell_integration` once the install_static constants are branded. There is no extra work beyond the installer registration done in PKG.
