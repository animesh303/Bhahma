# Tracking board

This is the single source of truth for task status. Rules are in [README.md](README.md).
Status values: `todo` · `in-progress` · `blocked` · `done` · `verified`.
`tools/check_specs.ps1` validates this table, so keep the column order intact.

## Milestone summary

| Milestone | Scope | Tasks | Verified |
|---|---|---|---|
| M0 | Toolchain and vanilla build | BUILD-T1 to T10 | 2 / 10 |
| M1 | Branding, lean defaults, performance page, container spike | LEAN-T1 to T9, COMPAT-T1 to T4, CONT-T1 | 0 / 14 |
| M2 | Navigation UI | NAV-T1 to T11 | 0 / 11 |
| M3 | AWS palette, omnibox and ARN linkify | CONT-T2 to T5, PAL-T1 to T8 | 0 / 12 |
| M4 | Containers and guardrails | CONT-T6 to T10, GUARD-T1 to T5 | 0 / 10 |
| M5 | AWS side panel | PANEL-T1 to T7 | 0 / 7 |
| M6 | Import, packaging, release | COMPAT-T5 to T6, PKG-T1 to T6 | 0 / 8 |

## Tasks

| Task | Title | Satisfies | Milestone | Status | Evidence | Notes |
|---|---|---|---|---|---|---|
| BUILD-T1 | Repo init and spec set | BUILD-R8 | M0 | verified | 2026-12-10: commit 79d0114; check_specs OK | |
| BUILD-T2 | tools/check_specs.ps1 | BUILD-R8 | M0 | verified | 2026-12-10: exit 0 on specs; negative test (GUARD-T5 row removed) exit 1 with 2 problems | |
| BUILD-T3 | tools/bootstrap.ps1 | BUILD-R1 | M0 | done | | Installed git, python, depot_tools; flags VS/SDK with exact fix. Idempotency proof after BUILD-T4 |
| BUILD-T4 | Install VS 2022 and Win11 SDK | BUILD-R1 | M0 | done | | VS 2022 Community and SDK Debugging Tools installed by the user; bootstrap reports all present |
| BUILD-T5 | Pagefile and Defender exclusion | BUILD-R5 | M0 | done | | Pagefile 35 GB (bootstrap). Norton (the active AV) exclusions for chromium\ and depot_tools\ added by the user 2026-12-10; not machine-verifiable |
| BUILD-T6 | Pin Chromium and write sync.ps1 | BUILD-R2, BUILD-R3 | M0 | in-progress | | src at 160.0.8195.19. Smart App Control turned off by the user (2026-12-10); dependency sync running detached (sync.log, sync.pid) |
| BUILD-T7 | Patch tooling | BUILD-R4 | M0 | done | | Proof needs checkout and first patch (BUILD-T10) |
| BUILD-T8 | build.ps1 and args | BUILD-R5 | M0 | done | | Proof (gn gen) needs VS and checkout |
| BUILD-T9 | First vanilla build | BUILD-R6 | M0 | todo | | 8–15 h on 16 GB |
| BUILD-T10 | //bhahma skeleton and test targets | BUILD-R3, BUILD-R7 | M0 | in-progress | | BUILD.gn files written; hook patch into //:gn_all after sync |
| LEAN-T1 | Audit pref and feature names | LEAN-R1, LEAN-R2, LEAN-R3, LEAN-R4, LEAN-R5, LEAN-R6, LEAN-R7 | M1 | todo | | |
| LEAN-T2 | lean_catalog and pref-override hook | LEAN-R1, LEAN-R3, LEAN-R4, LEAN-R6, LEAN-R7 | M1 | todo | | |
| LEAN-T3 | Feature-override hook | LEAN-R2, LEAN-R5 | M1 | todo | | |
| LEAN-T4 | Keep-on assertion test | LEAN-R8 | M1 | todo | | |
| LEAN-T5 | Disable variations and consent prompts | LEAN-R7, LEAN-R11 | M1 | todo | | |
| LEAN-T6 | bhahma://performance WebUI | LEAN-R9 | M1 | todo | | |
| LEAN-T7 | Toolbar memory indicator | LEAN-R12 | M1 | todo | | |
| LEAN-T8 | Benchmark and netlog scripts | LEAN-R10, LEAN-R11 | M1 | todo | | |
| LEAN-T9 | Memory benchmark vs stock | LEAN-R10 | M1 | todo | | |
| COMPAT-T1 | Branding | COMPAT-R4 | M1 | todo | | |
| COMPAT-T2 | Hide sign-in and API-keys infobar | COMPAT-R5 | M1 | todo | | |
| COMPAT-T3 | Manual extension and theme pass | COMPAT-R1, COMPAT-R2 | M1 | todo | | |
| COMPAT-T4 | Upstream extension and theme test subsets | COMPAT-R3 | M1 | todo | | |
| CONT-T1 | Spike: fixed partitions for tabs | CONT-R3, CONT-R8 | M1 | todo | | Highest technical risk |
| NAV-T1 | Spike: upstream vertical tabs and split view | NAV-R1, NAV-R6 | M2 | todo | | |
| NAV-T2 | Vertical rail and BrowserView hook | NAV-R1, NAV-R3 | M2 | todo | | |
| NAV-T3 | Spaces (tab groups in rail) | NAV-R2 | M2 | todo | | |
| NAV-T4 | Focus mode | NAV-R4 | M2 | todo | | |
| NAV-T5 | fuzzy_match component | NAV-R5 | M2 | todo | | |
| NAV-T6 | Command palette WebUI and providers | NAV-R5 | M2 | todo | | |
| NAV-T7 | Enable split view | NAV-R6 | M2 | todo | | |
| NAV-T8 | Local NTP | NAV-R7 | M2 | todo | | |
| NAV-T9 | MRU Ctrl+Tab | NAV-R8 | M2 | todo | | |
| NAV-T10 | Link hints (optional) | NAV-R9 | M2 | todo | | |
| NAV-T11 | Colour mixer and themes | NAV-R10 | M2 | todo | | |
| CONT-T2 | AWS mode switch | CONT-R1 | M3 | todo | | |
| CONT-T3 | aws_config_parser | CONT-R2 | M3 | verified | 2026-12-10: quickcheck_components.ps1 (MSVC /W4 /WX + gtest): AwsConfigParserTest 10/10 passed | Re-run under GN bhahma_unittests at BUILD-T10 |
| CONT-T4 | AwsProfileService | CONT-R2 | M3 | todo | | |
| CONT-T5 | AwsCliRunner | CONT-R5, PANEL-R2 | M3 | todo | | Shared with PANEL |
| PAL-T1 | ARN parser | PAL-R1 | M3 | verified | 2026-12-10: quickcheck_components.ps1 (MSVC /W4 /WX + gtest): ArnParserTest 4/4 passed | Re-run under GN bhahma_unittests at BUILD-T10 |
| PAL-T2 | ARN → console URL table | PAL-R2 | M3 | verified | 2026-12-10: quickcheck (MSVC /W4 /WX + gtest): ArnConsoleUrlTest 4/4 (40 ARN cases, all 15 required services deep-linked) | URL formats unconfirmed against the live console: spot-check with a real account. Re-run under GN at BUILD-T10 |
| PAL-T3 | Service catalog | PAL-R3 | M3 | todo | | |
| PAL-T4 | Omnibox ARN provider | PAL-R4 | M3 | todo | | |
| PAL-T5 | Omnibox aws keyword | PAL-R5 | M3 | todo | | |
| PAL-T6 | Palette AWS provider | PAL-R6 | M3 | todo | | |
| PAL-T7 | Component extension and private API | PAL-R7 | M3 | todo | | |
| PAL-T8 | ARN linkify script | PAL-R7 | M3 | todo | | |
| CONT-T6 | Container service and navigate inherit | CONT-R3 | M4 | todo | | Depends on CONT-T1 |
| CONT-T7 | Container session restore | CONT-R4 | M4 | todo | | |
| CONT-T8 | Console sign-in flow | CONT-R5 | M4 | todo | | |
| CONT-T9 | Colour band and account chip | CONT-R6 | M4 | todo | | |
| CONT-T10 | Container management UI | CONT-R7 | M4 | todo | | |
| GUARD-T1 | Env classifier | GUARD-R1 | M4 | todo | | |
| GUARD-T2 | Env frame tint | GUARD-R2 | M4 | todo | | |
| GUARD-T3 | Console destructive-dialog guard | GUARD-R3 | M4 | todo | | |
| GUARD-T4 | CLI mutation confirm | GUARD-R4 | M4 | todo | | |
| GUARD-T5 | Account mismatch infobar | GUARD-R5 | M4 | todo | | |
| PANEL-T1 | Side panel entry | PANEL-R1 | M5 | todo | | |
| PANEL-T2 | Panel WebUI shell and Mojo | PANEL-R1 | M5 | todo | | |
| PANEL-T3 | CLI tab | PANEL-R2 | M5 | todo | | |
| PANEL-T4 | CLI history redaction | PANEL-R2 | M5 | todo | | |
| PANEL-T5 | Logs tab | PANEL-R3 | M5 | todo | | |
| PANEL-T6 | Cost tab | PANEL-R4 | M5 | todo | | |
| PANEL-T7 | CLI detection | PANEL-R5 | M5 | todo | | |
| COMPAT-T5 | Chrome profile importer | COMPAT-R6 | M6 | todo | | |
| COMPAT-T6 | Default-browser check | COMPAT-R7 | M6 | todo | | |
| PKG-T1 | Version and about page | PKG-R3 | M6 | todo | | |
| PKG-T2 | Installer | PKG-R1 | M6 | todo | | |
| PKG-T3 | Portable zip | PKG-R2 | M6 | todo | | |
| PKG-T4 | Release benchmarks | PKG-R4 | M6 | todo | | |
| PKG-T5 | Update notifier | PKG-R5 | M6 | todo | | |
| PKG-T6 | Release notes | PKG-R6 | M6 | todo | | |
