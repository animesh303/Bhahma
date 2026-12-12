# 07 AWS side panel: design

Requirements: PANEL-R1 to PANEL-R5.

## Structure
```
src/bhahma/browser/ui/webui/aws_panel/
  aws_panel_ui.{h,cc}            WebUI controller for chrome://bhahma-aws-panel (TS + Lit)
  aws_panel_handler.{h,cc}       Mojo: bhahma.mojom.AwsPanelHandler
  aws_panel.mojom                RunCli(argv, profile, region) => stream; Cancel(run_id);
                                 TailLogs(group, filter, since) => stream; ListLogGroups(prefix);
                                 GetCost(profile, force_refresh); GetCliStatus()
src/bhahma/browser/ui/views/side_panel/
  aws_side_panel_coordinator.{h,cc}   registers SidePanelEntry (Id kBhahmaAws) when AWS mode on
```
- **Hook** (`0050-side-panel-bhahma-entry.patch`): add `kBhahmaAws` to `SidePanelEntry::Id`, and call the coordinator from `SidePanelUtil::PopulateGlobalEntries`.
- Streaming uses a Mojo `PendingRemote<AwsRunObserver>` (`OnStdout(chunk)`, `OnStderr(chunk)`, `OnExit(code)`). Chunks are batched every 100 ms or at 16 KB.

## Process handling (shared AwsCliRunner, from CONT-T5)
- `base::LaunchProcess` with an argv vector, `start_hidden=true`, stdout and stderr through pipes, and a job object with `kill_on_job_close`. Closing the job kills the whole tree.
- The environment is the inherited env plus `AWS_PROFILE`, `AWS_REGION` and `AWS_PAGER=""`. Without `AWS_PAGER=""`, the CLI would block on `less`.
- A `base::SequencedTaskRunner` (`MayBlock`) reads the pipes. The runner object is owned by the handler, so destroying the handler cancels every run (PANEL-R1 AC2).
- The tokeniser follows the POSIX-like quoting rules of `base::SplitStringUsingSubstr`, written by us and unit-tested with quotes and escapes.

## Cost (PANEL-R4)
- `ce get-cost-and-usage --time-period Start=<month-1st>,End=<tomorrow> --granularity MONTHLY --metrics UnblendedCost --group-by Type=DIMENSION,Key=SERVICE`
- `ce get-cost-forecast --time-period Start=<tomorrow>,End=<next-month-1st> --metric UNBLENDED_COST --granularity MONTHLY`
- Results are cached in the `bhahma.aws.cost_cache` pref, keyed by account ID, with a timestamp.

## History redaction (PANEL-R2 AC4)
Before saving a command, these are redacted (`components/aws/cli_args`): the value of any option whose name contains `secret`, `password` or `token` (so `--master-user-password` too), `--cli-input-json`/`--cli-input-yaml` contents, the value in `configure set <secret name> <value>`, and AWS access key IDs (`AKIA`/`ASIA` + 16). The CLI input must start with `aws` and is tokenised without a shell (`ParseAwsCommand`).

## As built (2026-12-12)
- **Entry (PANEL-T1).** Patch 0023 adds `SidePanelEntryId::kBhahmaAws` and creates or destroys a per-window `bhahma::aws_panel` coordinator from `browser_window_features.cc`. The coordinator lives in a map in //bhahma, not in a member, so `browser_window_features.h` is not touched. It registers the entry only while `bhahma.aws.enabled` is on, and closes and deregisters it when AWS mode goes off. Chromium 160's side panel header needs an action item, so patch 0012 adds `kActionSidePanelShowBhahmaAws` and `CreateAwsSidePanelAction()` to BrowserActions. The design's `SidePanelUtil::PopulateGlobalEntries` hook no longer exists upstream. The task manager labels the panel with Chromium's "Side panel" string, since Bhahma has no string resources.
- **No cached view (PANEL-R1 AC2).** The side panel keeps a hidden entry's view for reuse; the coordinator drops the AWS panel's on `OnEntryHidden`, so closing or replacing the panel destroys the WebUI, its handler and every process it started.
- **WebUI (PANEL-T2).** chrome://bhahma-aws-panel is a TopChromeWebUIController (WebUI name `BhahmaAwsPanel`, a histogram variant added by 0012), registered by patch 0008, enabled only in AWS mode. One `AwsPanelHandler` per panel owns an `AwsCliRunner` and every `PanelRun`; streaming goes to a per-run `RunObserver` remote, batched every 100 ms or 16 KB as valid UTF-8. The active tab's container comes from `containers::SessionContainerId` and `IdentityForContents`; the handler follows the window's active tab.
- **CLI (PANEL-T3/T4, GUARD-T4).** `ParseAwsCommand` makes the argv; `--profile` in the input is rejected (the profile is chosen in the panel and passed as `AWS_PROFILE`). One CLI run at a time; 15 min timeout; 5 MB cap. History is `bhahma.aws.panel_cli_history[<container id or "none">]`, redacted by `AddToCliHistory`. A mutating command for a profile classified `prod` returns `kNeedsConfirmation`; the page asks for the account ID (or the profile name when the account is unknown) before re-sending with `confirmed`.
- **Logs (PANEL-T5).** Values that could look like options use the `--opt=value` form (`--log-group-name-prefix=`, `--since=`, `--filter-pattern=`); group names and `since` are validated. The page keeps a 10,000-line ring; pause stops rendering, not collecting. An active-tab change to another profile cancels the tail.
- **Cost (PANEL-T6).** Both queries run with `AWS_REGION=us-east-1` (Cost Explorer's endpoint). Dates are UTC. On the last day of the month there is no forecast. The cache key is the account ID, else `profile:<name>`.
- **No CLI (PANEL-T7).** `FindAwsExecutable` then `aws --version` on first `GetState`; "Check again" repeats it. Tests use `AwsCliRunner::SetPathOnlyForTesting` so an installed CLI outside PATH is not found.
- Entry points: the palette result "AWS panel" (also found by "logs", "cli", "cost").
- The handler calls the embedder's `ShowUI()` once the page has rendered. Without it the side panel keeps the entry in its loading state, and that view outlives a close.
- The page batches output into the DOM every 100 ms and shows at most the last 1 MB of a run, with a note. The run itself still streams up to the 5 MB cap, and the truncation notice reports that cap.
- The handler closes its Mojo receiver before destroying pending queries, so a panel closed mid-query drops its replies cleanly.
