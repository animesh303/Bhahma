# 08 AWS guardrails: design

Requirements: GUARD-R1 to GUARD-R5.

## Classification (R1)
`src/bhahma/components/aws/env_classifier.{h,cc}` is pure and unit-tested:
- `AwsEnv Classify(const AwsProfile&, const std::vector<EnvRule>&)`
- The rules are stored in the `bhahma.aws.env_rules` pref as `{pattern, env}` entries, compiled with RE2.

## Visual signal (R2)
- New colour IDs `kColorBhahmaProdFrame` and `kColorBhahmaStagingFrame`, added in `bhahma_color_mixer.cc`. They mix a fixed red or amber with the theme frame colour at 60%, then check contrast and adjust lightness until it is at least 3:1.
- `BrowserFrame` reads the active tab's container env through `ContainerTabHelper` and overrides the frame colour IDs (`0060-frame-env-tint.patch`, in the `BrowserNonClientFrameView::GetFrameColor` path). It updates on `TabStripModelObserver::OnTabStripModelChanged` (activation).

## Console guardrails (R3, R5)
- `guardrails.js` in `aws_helper_ext` is registered only for console hosts, and only if the tab's container env is prod or staging. The service worker asks `bhahmaAwsPrivate.getTabEnv(tabId)` before injecting through `chrome.scripting.executeScript`.
- A `MutationObserver` watches for `[role=dialog]` and scans its buttons with the label regex. On a match:
  1. Inject a banner element at the top of the dialog.
  2. Set `disabled` on the confirm button and add a text input.
  3. Re-enable the button when the input equals the profile name.
- Failing open: every step is wrapped in try/catch. Errors are posted to the service worker, which stores the last 20 in a `chrome.storage.session` ring shown on the settings page.
- Account mismatch (R5): read the account ID from the console's navigation account menu by matching a 12-digit pattern near the `data-testid` of the account menu button. The candidate selectors are kept in one list at the top of `guardrails.js` so they are easy to update.

## CLI guard (R4)
- `src/bhahma/components/aws/cli_mutation.{h,cc}`: `bool IsMutating(const std::vector<std::string>& argv)` uses the verb-prefix table, plus special cases for `s3`.
- `AwsPanelHandler::RunCli` checks `IsMutating && env==prod`. If so, it returns `NeedsConfirmation`, and the UI re-sends with `confirmed=true`.
