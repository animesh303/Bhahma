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
4. Session restore: `container_id` is stored in `SessionService` extra data (`sessions::SerializedNavigationEntry` / tab extra data key `bhahma_container`), and is read in `SessionRestore` through `0031-containers-session.patch`.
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

## Colour and chip (CONT-R6)
- Colour = `bhahma_color` (a named palette colour), or `palette[hash(account_id) % 8]`.
- The chip lives in a `LocationBarView` leading slot, added by `0032-omnibox-leading-chip.patch`. It is shown only for container tabs.

## Risks
| Risk | Likelihood | Mitigation |
|---|---|---|
| Fixed-partition semantics for regular tabs are unsupported or buggy | Medium–high | Spike first (M1). CONT-R8 fallback. |
| Extensions see container tabs as normal-profile tabs | Expected | Document it. Extensions run in the profile and can access container tabs like any tab, the same as Firefox containers. |
| The federation endpoint changes | Low | Isolated in `console_signin.cc`. An integration test is run manually against a sandbox account. |
