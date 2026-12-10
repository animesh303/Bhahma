# Product vision

## Problem
Mainstream Chromium browsers ship many always-on services: prediction, AI model downloads, shopping, telemetry and sync. These cost RAM, CPU, disk and network for users who never asked for them.

Engineers who work in AWS have a second problem. They juggle several accounts and roles in one browser, and the console doesn't help with that:
- Staying signed in to two accounts at once is awkward.
- It is easy to act in prod while thinking you are in dev.
- Getting from an ARN in a log, ticket or chat message to the resource takes several manual steps.

## Vision
A browser that feels instant and stays quiet in the background. It is fully Chrome-compatible, and it can be switched into a cockpit for AWS work.

## Personas
| Persona | Needs |
|---|---|
| **Power user** | Low memory use with many tabs, keyboard navigation, their Chrome extensions and themes. |
| **AWS engineer** | Several accounts signed in side by side, a clear signal for which account, role and region each tab is in, a fast jump from an ARN to the console, and protection from destructive mistakes in prod. |
| **Low-spec laptop user** | Long battery life, and no background downloads of things they didn't ask for. |

## Goals
1. **Lean:** the idle memory of 20 tabs after 15 minutes is at least 30% below stock Chrome on the same Chromium version (LEAN-R10).
2. **Fast:** cold start is no slower than stock Chrome, and the Speedometer 3 score is within ±3% of it.
3. **Compatible:** any Chrome Web Store extension or theme that works in Chromium works in Bhahma.
4. **AWS-native:** with AWS mode on, any ARN reaches its console page in one action, and two accounts can be used side by side in one window.

## Non-goals
- A new rendering engine, or changes to Blink or V8 behaviour.
- Google account sync. Forks cannot get the API keys.
- Bundled AI assistants or cloud services of our own.
- Storing AWS credentials. Bhahma always delegates to AWS CLI v2.
- macOS and Linux builds in v1. The design keeps them possible, but only Windows is built and tested.

## Success metrics
| Metric | Target | Measured by |
|---|---|---|
| Working set, 20 tabs, after 15 min | ≤ 70% of stock Chrome | `tools/bench_memory.ps1` (PKG-R4) |
| Cold start to first paint | ≤ stock Chrome | `tools/bench_startup.ps1` (PKG-R4) |
| Speedometer 3 | within ±3% of stock Chrome | manual run |
| Background network requests in the first 10 min of idle | 0 to Google services, except Safe Browsing list updates | netlog review (LEAN-R11) |
| Time from pasting an ARN to the resource page | 1 action | PAL browser test |
