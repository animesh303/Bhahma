# 05 AWS mode and containers: design

Requirements: CONT-R1 to CONT-R8. ADR: [0002](../../docs/adr/0002-containers-via-storage-partitions.md), [0003](../../docs/adr/0003-aws-via-cli-v2.md).

## Context: why not just use the console's own multi-session?
The AWS console supports a limited number of simultaneous identities (multi-session). Bhahma containers add:
- no identity cap
- sign-in driven directly by `~/.aws/config` profiles, so there's no clicking through SSO portals
- per-account colour and environment signals (GUARD)
- isolation that also covers non-AWS SaaS sign-ins tied to a particular account

## Components
```
src/bhahma/components/aws/
  aws_config_parser.{h,cc}     INI parser -> std::vector<AwsProfile> (pure; unit-tested)          CONT-R2
  aws_profile.h                struct AwsProfile {name, type, region, account_id, role_name, env, color}
  console_url.{h,cc}           region from URL, console host helpers (shared with PAL)             CONT-R6
src/bhahma/browser/aws/
  aws_mode.{h,cc}              pref bhahma.aws.enabled (default false); KeyedService gate           CONT-R1
  aws_profile_service.{h,cc}   KeyedService; loads config lazily; FilePathWatcher while observed     CONT-R2
  aws_cli_runner.{h,cc}        spawns `aws` with argv on ThreadPool; streaming + cancel (shared w/ PANEL)
  container_service.{h,cc}     container registry pref bhahma.aws.containers {id -> profile, color}  CONT-R3,R7
  container_tab_helper.{h,cc}  WebContentsUserData: container id on each tab                        CONT-R3,R4
  console_signin.{h,cc}        export-credentials -> federation getSigninToken -> login nav          CONT-R5
src/bhahma/browser/ui/views/aws/
  account_chip_view.{h,cc}     omnibox-leading chip                                                 CONT-R6
```

### As built (CONT-T2, CONT-T4, CONT-T5, 2026-12-12)
- AWS mode is the profile pref `bhahma.aws.enabled` (off, listed on bhahma://performance). `AwsProfileServiceFactory::GetForProfile` returns null while it is off, so nothing reads `~/.aws/config` and no watcher runs. Like every Bhahma KeyedService factory, it is built in `ChromeBrowserMainExtraPartsProfiles` (patch 0002); otherwise a DCHECK fires.
- `AwsProfileService` reads `AWS_CONFIG_FILE` or `~/.aws/config` lazily on a ThreadPool runner (1 MB cap). It re-reads on file change only while it has observers. It never opens the credentials file or the SSO caches.
- `AwsCliRunner` is Windows-only for now. It runs only a file named `aws.exe`, found on PATH or in the AWS CLI v2 install dir. The argv vector is quoted per `CommandLineToArgvW` and no shell is involved. Stdin is NUL and stdout/stderr go through pipes, read off-thread and posted back in chunks. The process runs in a job object with kill-on-close, so a timeout, `Cancel()` or destroying the job kills the whole tree. Output is capped, with a `truncated` flag.
- Tests use a fake `aws.exe` (`//bhahma/browser/aws:fake_aws`, built to `<out>/fake_aws/`). No test runs the real CLI or touches `~/.aws`.

## Isolation approach (CONT-R3), validated by spike CONT-T1
1. The partition is `content::StoragePartitionConfig::Create(profile, "bhahma-ct", <container_id>, /*in_memory=*/false)`.
2. A container tab is created with `content::WebContents::CreateParams` whose `site_instance` comes from `SiteInstance::CreateForFixedStoragePartition(profile, url, config)`.
3. **The hard part is keeping new SiteInstances in the partition.** That applies to cross-site navigations (AC3) and popups (AC2).
   - Hook `ChromeContentBrowserClient::GetStoragePartitionConfigForSite`. It is site-keyed, not tab-keyed, so on its own it is not enough.
   - Upstream already supports guest and `<webview>` content with fixed partitions. The spike checks whether a regular tab `WebContents` keeps a fixed partition for cross-site navigations, the way guests do (the `SiteInstanceImpl` fixed-partition flag carries across BrowsingInstance swaps).
   - For popups and new tabs, `ChromeContentBrowserClient::OverrideWebPreferences` is not the right place. Instead, `Browser::AddNewContents` / `chrome::Navigate` (`NavigateParams.source_contents`) is hooked so that a new tab opened from a container tab is created in the same partition. Patch `0030-containers-navigate-inherit.patch`.
4. Session restore (as built, CONT-T7: patch 0021, session tab extra data key `bhahma_container`, written in `SessionServiceBase::TabInserted` and `BuildCommandsForTab` so rebuilds keep it, and in `BrowserLiveTabContext::GetExtraDataForTab` for Ctrl+Shift+T. `CreateRestoredTab` creates the WebContents with the container's SiteInstance. An unknown container, or AWS mode off, restores a normal tab. sessionStorage of a container tab is not restored, because the restored namespace belongs to the default partition). Planned: `container_id` is stored in `SessionService` extra data (`sessions::SerializedNavigationEntry` / tab extra data key `bhahma_container`), and is read in `SessionRestore` through `0031-containers-session.patch`.
5. If any of points 3 or 4 fails in the spike → CONT-R8 fallback (one Chrome profile per container, using `ProfileManager::CreateProfileAsync` with a hidden-from-picker flag).

## Spike result (CONT-T1, 2026-12-11)
Go: fixed storage partitions meet CONT-R3 in regular tabs, given patches 0005 (noopener popups, content) and 0006 (new tabs from `chrome::Navigate`). Cookie isolation, cross-site navigations, `window.open` with an opener, reload and back already work upstream. The CONT-R8 fallback is not used. The full table is in [ADR 0002](../../docs/adr/0002-containers-via-storage-partitions.md#spike-result). The patch numbers above (0030/0031) were placeholders. Patches are numbered in series order; session restore gets the next free number when CONT-R4 is built.

### As built (CONT-T6, 2026-12-12)
- A tab is in a container exactly when its main frame's StoragePartition has domain `bhahma-ct`. The partition name is the container id (`c<N>`, from a counter pref, so ids and partitions are never reused). The registry `bhahma.aws.containers` maps id to {profile, colour}. `ContainerService` (`//bhahma/browser/containers`) exists only while AWS mode is on, and only for regular profiles: incognito never gets containers.
- `ContainerService::OpenTab` creates the WebContents with a SiteInstance fixed to the partition. Popups and link-opened tabs inherit it through patches 0005 and 0006.
- Patch 0006 was narrowed in CONT-T6. A new tab inherits only when the navigation carries a source SiteInstance or an initiator origin (middle-click, "Open link in new tab"). Chromium fills `source_contents` in for every navigation, so the spike's version also put Ctrl+T, omnibox and bookmark tabs in the container.
- Patch 0017 calls `OnTabCreated()` from `TabFeatures::Init` and from its discard path. Container tabs get a `ContainerTabHelper`, which looks up the AWS profile, classifies its environment (GUARD-R1) and sets the console guard context (GUARD-R3). It follows config-file changes.
- Memory Saver discards tabs in place in Chromium 160 (`kWebContentsDiscard`), so a discarded container tab keeps its partition and sign-in (`ContainersBrowserTest.DiscardKeepsContainer`).

## Console sign-in flow (CONT-R5)
```
User: Open console (profile P)
 -> AwsCliRunner: aws configure export-credentials --profile P --format process     (JSON on stdout)
      on "Token has expired"/SSO error -> prompt "Run aws sso login --profile P" -> run -> retry once
 -> SimpleURLLoader (in container partition, no cookies needed):
      POST https://signin.aws.amazon.com/federation
           Action=getSigninToken&Session={"sessionId","sessionKey","sessionToken"}
      -> {"SigninToken": "..."}
 -> credentials dropped from memory (SecureZero on the std::string buffers)
 -> Navigate container tab to
      https://signin.aws.amazon.com/federation?Action=login&Issuer=Bhahma&Destination=<console url for region>&SigninToken=<t>
    with NavigateParams excluding it from history (transition flag + HistoryTabHelper hook that skips
    signin.aws.amazon.com/federation URLs), and crash-key/URL logging scrubbed for that host.
```
- GovCloud and China partitions: the federation endpoint is chosen by the partition parsed from the region (`signin.amazonaws-us-gov.com`, `signin.amazonaws.cn`).

### As built (CONT-T8, 2026-12-12)
- `containers::OpenConsole()` (console_signin.cc) is a self-owned flow. It waits for the profile service to load, rejects static-key profiles (AC4), finds `aws.exe` off the UI thread, then runs `configure export-credentials`. An expired SSO session (stderr mentions SSO plus expired, refresh failed or `sso login`) asks once through a callback. The UI version uses a question box. After a yes it runs `aws sso login --profile P` (5 min timeout) and retries once (AC2). Credentials without a session token count as static keys.
- **Change from the plan above:** the login URL is never navigated in a tab. The getSigninToken POST is a browser-process `SimpleURLLoader` with credentials omitted. The login GET is a second browser-process loader on the container partition's URL loader factory (credentials included, site-for-cookies set to the login URL). Its 302 to `Destination` sets the console cookies in the partition, and the loader stops at the redirect. The container tab is then opened directly at the console home. So the token never reaches a tab, history, the session file or a renderer, and no HistoryTabHelper hook was needed. `NoTokenInHistoryOrTabs` asserts this (AC3).
- Credential JSON, the Session parameter and the sign-in token are wiped (`SecureZero`) once used. Errors carry only the CLI's first stderr line (at most 300 characters).
- Entry point: the palette lists "Open console: <profile>" for every profile except static-key ones (id `aws-console:<name>`, subtitle account · role · region). Activating one checks that the profile exists, then calls `OpenConsoleFromUi`, which shows any error in a warning box. bhahma://settings/aws (CONT-T10) and the side panel will reuse the same call.
- No upstream patch. The tests use fake_aws (`FAKE_AWS_SSO_MARKER`, `FAKE_AWS_CREDS=static`) and an embedded server that plays the federation endpoint (`SetFederationEndpointForTesting`).
- Still to do: the spec's manual check against a real SSO profile. No real CLI is installed on the build box.

## Colour and chip (CONT-R6)
- Colour = `bhahma_color` (a named palette colour), or `palette[hash(account_id) % 8]`.
- The chip lives in a `LocationBarView` leading slot, added by `0032-omnibox-leading-chip.patch`. It is shown only for container tabs.

### As built (CONT-T9, 2026-12-12)
- `containers::IdentityForContents()` (container_identity.cc) builds what a container tab shows from its ContainerTabHelper: profile, account, role, region and env, plus the band colour. The region comes from the visible console URL (`region=` query first, then the `<region>.console.aws.amazon.com` host, https only), else the profile's `region`.
- Band colour: the container's colour, else `bhahma_color`, chosen from eight named colours (blue, turquoise, green, yellow, orange, red, pink, purple). Otherwise `base::PersistentHash(account_id)` (the profile name when there is no account) % 8. The band is 3 px: on the leading edge of vertical tabs and along the bottom of horizontal ones. Patch 0019 paints it from both `Tab::OnPaint` and `TabView::OnPaint`. On the active tab, prod and staging override it with red or amber (GUARD-R2).
- Chip: `AccountChipView`, a label shown as "PROD · acme-prod · 111122223333 · Admin · eu-west-1". It is added after the location icon by patch 0018 (not 0032), elided at half the omnibox width, and hidden in keyword mode. Prod and staging chips are solid red or amber; others are a 25% tint of the band colour. The accessible name and tooltip are a full sentence: "AWS container acme-prod, production, account …, role …, region …" (AC2).
- Updates: ContainerTabHelper raises `INVALIDATE_TYPE_TAB | INVALIDATE_TYPE_URL` whenever its profile, env or colour changes, so the tab repaints and the location bar updates the chip.
- Known limit: a container tab opened directly on `about:blank` reports the default partition (its initial document is not committed in the container's SiteInstance), so it shows no chip or band until it navigates. Real container tabs always open on a console URL.
- Still to do: a visual check in the real browser, once bhahma://settings/aws can open a container without signing in (CONT-T10).

### As built (CONT-T10, 2026-12-12)
- `bhahma://settings/aws` is served as `chrome://bhahma-settings/aws`, a Mojo WebUI in //bhahma/browser/ui/webui/aws_settings with its front end in //bhahma/browser/resources/aws_settings, registered by patch 0008. It is one page for all profiles in the CLI config. Each row shows account · role · region, the environment, the band colour and a colour picker (automatic or one of the eight names). Its actions are Sign in (CONT-R5; hidden for static keys), Open tab (a container tab at the console home, no sign-in), Sign out (clear data) and Delete container. Containers whose profile has left the config are listed separately, with Delete only. The same page edits the environment rules (GUARD-R1) and shows the console guard's diagnostics (GUARD-R3 AC2).
- Delete closes the container's tabs, clears the partition at once (everything but the shader cache, as `AsyncObliterateStoragePartition` does) and drops it from the registry. Its directory goes in `bhahma.aws.containers_pending_delete`. A loaded partition cannot be deleted while the browser runs, and content's obliterate works per domain, which would take every container. At the next start `ContainerService`, now created with the profile, removes the queued directories before anything can load them. It only removes paths under `<profile>/Storage/ext/bhahma-ct`. Ids are never reused, so a new container for the same profile starts empty.
- Clear data uses the same clearing and keeps the container.
| Risk | Likelihood | Mitigation |
|---|---|---|
| Fixed-partition semantics for regular tabs are unsupported or buggy | Medium–high | Spike first (M1). CONT-R8 fallback. |
| Extensions see container tabs as normal-profile tabs | Expected | Document it. Extensions run in the profile and can access container tabs like any tab, the same as Firefox containers. |
| The federation endpoint changes | Low | Isolated in `console_signin.cc`. An integration test is run manually against a sandbox account. |
