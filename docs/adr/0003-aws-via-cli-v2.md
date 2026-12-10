# ADR 0003: Talk to AWS through AWS CLI v2, not an embedded SDK

- Status: Accepted (2026-12-10)
- Relates to: CONT-R5, PANEL-R2 to PANEL-R5, constraint C5

## Context
The AWS features need credentials (SSO, assume-role, credential_process) and API calls (logs, cost explorer). Embedding the AWS C++ SDK in Chromium would add a large dependency, a second HTTP and crypto stack, and our own credential-resolution logic. All of those would need maintaining and security review.

## Decision
- Every AWS interaction shells out to `aws` (CLI v2) on `PATH`, with argv vectors and no shell.
- Credentials for console sign-in come from `aws configure export-credentials`. They are kept in memory only for the federation request, then dropped.
- Bhahma never reads or writes `~/.aws/credentials` or SSO token caches itself.

## Consequences
- The CLI's credential resolution is always current, including SSO, MFA prompts in the CLI and credential_process.
- No credential storage in the browser, which gives a small attack surface.
- The AWS features need CLI v2 installed (PANEL-R5 handles a missing CLI).
- Each call pays process-start latency (about 300–800 ms). That's acceptable for user-initiated actions. Log tail uses one long-lived process.
