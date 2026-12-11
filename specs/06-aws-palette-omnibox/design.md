# 06 AWS palette and omnibox: design

Requirements: PAL-R1 to PAL-R7.

## Components
```
src/bhahma/components/aws/
  arn.{h,cc}                 struct Arn {partition, service, region, account, resource_type, resource_id, raw}
                             std::optional<Arn> ParseArn(std::string_view)                          PAL-R1
  arn_console_url.{h,cc}     GURL ConsoleUrlForArn(const Arn&) - table of {service, resource_type, template}  PAL-R2
  service_catalog.{h,cc}     parsed on first use from resources/services.json                       PAL-R3
  resources/services.json    [{ "id":"lambda","name":"Lambda","aliases":["fn","functions"],"path":"/lambda/home?region={region}#/functions" }, ...]
                             optional "global": true for services on console.aws.amazon.com (IAM, Route 53...)
  embed_json.py              GN action: services.json -> gen services_json.h (kServicesJson). Keeps the
                             component //base-free (no ResourceBundle) and testable by quickcheck
src/bhahma/browser/autocomplete/
  aws_provider.{h,cc}        AutocompleteProvider (TYPE_BHAHMA_AWS)                                  PAL-R4, R5
src/bhahma/browser/palette/
  aws_palette_provider.{h,cc} PaletteProvider impl                                                   PAL-R6
src/bhahma/resources/aws_helper_ext/
  manifest.json (component, MV3), arn_linkify.js, hover_card.css, guardrails.js (GUARD)               PAL-R7
```

## Console URL templates (PAL-R2), with examples
| Service / type | Template |
|---|---|
| lambda / function | `https://{region}.console.aws.amazon.com/lambda/home?region={region}#/functions/{id}` |
| s3 / bucket | `https://s3.console.aws.amazon.com/s3/buckets/{bucket}` |
| s3 / object | `https://s3.console.aws.amazon.com/s3/object/{bucket}?prefix={key}` |
| iam / role | `https://console.aws.amazon.com/iam/home#/roles/details/{name}` (the path is stripped) |
| ec2 / instance | `https://{region}.console.aws.amazon.com/ec2/home?region={region}#InstanceDetails:instanceId={id}` |
| logs / log-group | `https://{region}.console.aws.amazon.com/cloudwatch/home?region={region}#logsV2:log-groups/log-group/{id_enc2}` |
| dynamodb / table | `https://{region}.console.aws.amazon.com/dynamodbv2/home?region={region}#table?name={id}` |
| states / stateMachine | `https://{region}.console.aws.amazon.com/states/home?region={region}#/statemachines/view/{arn_enc}` |

`{id_enc2}` is the console's double-encoding: `/` becomes `$252F`. The full table lives in code with a comment per row. Hosts for GovCloud and China are swapped by partition (`console.amazonaws-us-gov.com`, `console.amazonaws.cn`).

## Omnibox (PAL-R4, R5)
- **Hook** (`0040-omnibox-aws-provider.patch`): in `AutocompleteController`'s provider set, add `bhahma::AwsProvider`. The new enum value sits behind `#if BUILDFLAG(BHAHMA)` in `AutocompleteProvider::Type`.
- `AwsProvider::Start`:
  - It returns immediately if AWS mode is off.
  - If the input is an ARN, it returns one match with relevance 1500 (above URL-what-you-typed) and `allowed_to_be_default_match = true`.
  - For the `aws ` keyword it returns catalog matches.
- Container routing: the match carries a `bhahma_container_id` in `AutocompleteMatch::additional_info`. A hook in `OmniboxEditModel::OpenMatch` routes it to `ContainerService::OpenInContainer`.

### As built (PAL-T4, PAL-T5, 2026-12-12)
- Hook patch 0015 (not 0040). `AutocompleteProvider::kBhahmaAws = 1 << 28` with no build flag (Bhahma always builds it). The provider is created through a virtual `AutocompleteProviderClient::CreateBhahmaAwsProvider()` that returns null upstream, so `//components/omnibox` keeps no dependency on `//bhahma`. `ChromeAutocompleteProviderClient` returns `bhahma::aws::AwsProvider`, which is in the default provider set and inert while AWS mode is off.
- ARN input gives one match at relevance 1500. `aws <query>` gives up to 5 catalog matches from 1450, and only the first may be default. The region comes from the current console tab's URL, or the default region.
- Container routing (`bhahma_container_id`, and AC2 of PAL-R4) waits for containers (CONT-T6). The match already carries the account in `additional_info` ("bhahma_aws_account"). PAL-R5's history part is not built.

## Component extension (PAL-R7, GUARD)
- It is loaded through `ComponentLoader::Add` (`0041-component-loader-bhahma.patch`) only while AWS mode is on, and unloaded when it is turned off.
- Content scripts are registered dynamically with `chrome.scripting.registerContentScripts` according to the prefs:
  - linkify: `<all_urls>`, `run_at: document_idle`
  - guardrails: `*://*.console.aws.amazon.com/*` and the GovCloud and China hosts
- It talks to native code through `chrome.runtime.sendMessage`. That goes to the extension's service worker, which calls a private API `chrome.bhahmaAwsPrivate` (open in console or container, get the tab's container env). It is defined in `src/bhahma/browser/extensions/api/bhahma_aws_private.idl` and allow-listed to this extension's ID only.
- The linkify algorithm:
  1. A `TreeWalker` over text nodes, skipping script, style, input, textarea and contenteditable.
  2. A regex `arn:(aws|aws-us-gov|aws-cn):[a-z0-9-]+:[a-z0-9-]*:\d{0,12}:[^\s"'<>]+` with a trailing-punctuation trim.
  3. Matches are wrapped in `<bhahma-arn>` custom elements (shadow DOM styles, so no page CSS leaks either way).
  4. Batches are processed in `requestIdleCallback`.

### As built (PAL-T7, PAL-T8, 2026-12-12)
- There is one small component extension per feature, not one shared extension: `arn_links` (PAL-R7), `link_hints` (NAV-R9), and `console_guard` (GUARD-R3, later). They live in `src/bhahma/browser/resources/extensions/`, are copied to `<out>/resources/bhahma/<name>/`, and have fixed IDs from a manifest `key`. Patch 0016 adds the IDs to Chromium's component-extension allowlist.
- `bhahma::extensions::ComponentExtensionManager` (a KeyedService created with the profile) watches the prefs. It reads the manifest off the UI thread, calls `ComponentLoader::Add` while the feature is on and `Remove` when it is turned off. Nothing is loaded by default.
- **No private API.** "Open in console" sends a message to the service worker, which opens `chrome://bhahma-arn/?arn=...`. That WebUI (patch 0008) converts the ARN to a console URL in C++ (PAL-R2) and redirects. It is inert while AWS mode is off and serves no script (CSP `script-src 'none'`). "Open in container" waits for CONT-T6.
- Linkify as built:
  - An XPath query `.//text()[contains(., 'arn:')]` picks candidate text nodes in native code, so other text nodes never get a JS wrapper in the isolated world.
  - The skip check is attribute-only (`closest()` on the skip list plus `[contenteditable]`), because `isContentEditable` forces a style recalc.
  - Wrapped ARNs are styled inline (`!important`, set through CSSOM) instead of a shadow root per ARN; the hover card keeps its shadow root.
- AC1 is measured by `ComponentExtensionsBrowserTest.LinkifyPerf` on a 5,000-text-node page with 1% ARNs: about 0.9 ms per 1,000 in the dev build. The 1,000-node page costs about 2.3–3 ms in total, because about 1.5 ms of it is the one-time cost per page of a content script's first DOM calls in its isolated world (bindings and regex compilation), which no per-node work can remove.
- Per-site off (AC3): "Off on this site" stores the host and re-registers the dynamic content script with `excludeMatches`.

## Implementation notes (PAL-T1, PAL-T2)
- `arn.{h,cc}` and `arn_console_url.{h,cc}` are pure C++20 with no `//base` dependency, so `tools/quickcheck_components.ps1` can test them without a Chromium build. `ConsoleLinkForArn` returns `{std::string url, bool deep_link}`, not a `GURL`; browser code wraps the string.
- The mapping is one small function per service, not a flat template table: log names need double-encoding, ECS needs cluster/service splitting, Lambda qualifiers become `/aliases/` or `/versions/`, and Secrets Manager ARNs carry a random 6-character suffix that must be stripped.
- Console URL formats come from the console as known when written (2026-12). AWS changes them occasionally, so PAL-T2's unit tests prove the implemented mapping only. A manual spot check against a live account is still recorded in TRACKING.
