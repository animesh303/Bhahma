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
