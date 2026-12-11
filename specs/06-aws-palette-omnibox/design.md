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

## Implementation notes (PAL-T1, PAL-T2)
- `arn.{h,cc}` and `arn_console_url.{h,cc}` are pure C++20 with no `//base` dependency, so `tools/quickcheck_components.ps1` can test them without a Chromium build. `ConsoleLinkForArn` returns `{std::string url, bool deep_link}`, not a `GURL`; browser code wraps the string.
- The mapping is one small function per service, not a flat template table: log names need double-encoding, ECS needs cluster/service splitting, Lambda qualifiers become `/aliases/` or `/versions/`, and Secrets Manager ARNs carry a random 6-character suffix that must be stripped.
- Console URL formats come from the console as known when written (2026-12). AWS changes them occasionally, so PAL-T2's unit tests prove the implemented mapping only. A manual spot check against a live account is still recorded in TRACKING.
