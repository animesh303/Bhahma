// Copyright 2026 The Bhahma Authors.
//
// AWS mode, the master switch for every AWS feature (CONT-R1). Off by default.
// While it is off nothing AWS-related is created: no profile service, no
// subprocess, no read of ~/.aws, no UI, no omnibox or palette provider, no
// component-extension script. Every AWS entry point checks IsAwsModeEnabled()
// first. The switch is listed on bhahma://performance.

#ifndef BHAHMA_BROWSER_AWS_AWS_MODE_H_
#define BHAHMA_BROWSER_AWS_AWS_MODE_H_

class PrefRegistrySimple;
class PrefService;

namespace bhahma::aws {

inline constexpr char kAwsModeEnabledPref[] = "bhahma.aws.enabled";
// PAL-R7: underline ARNs in pages (within AWS mode, on by default).
inline constexpr char kLinkifyArnsPref[] = "bhahma.aws.linkify_arns";
// GUARD-R3: console guardrails (within AWS mode, on by default).
inline constexpr char kConsoleGuardrailsPref[] = "bhahma.aws.guardrails";
// PANEL-R2 AC4: side panel CLI history, {container key: [redacted commands]}.
inline constexpr char kPanelCliHistoryPref[] = "bhahma.aws.panel_cli_history";
// PANEL-R4 AC1: Cost tab results, {account key: {fetched, ...}}, 6 h cache.
inline constexpr char kCostCachePref[] = "bhahma.aws.cost_cache";
// CONT-R3, CONT-R7: the container registry, a list of
// {"id": "c<N>", "profile": <AWS profile name>, "color": <name or "">}.
inline constexpr char kContainersPref[] = "bhahma.aws.containers";
// The next container id number; ids are never reused.
inline constexpr char kContainersNextIdPref[] = "bhahma.aws.containers_next_id";
// Partition directories of deleted containers, removed at the next start
// (CONT-R7): a loaded partition cannot be deleted while the browser runs.
inline constexpr char kContainersPendingDeletePref[] =
    "bhahma.aws.containers_pending_delete";

// Registers Bhahma's AWS profile prefs. Called by hook patch 0002 before the
// lean defaults are applied.
void RegisterProfilePrefs(PrefRegistrySimple* registry);

bool IsAwsModeEnabled(const PrefService& profile_prefs);

}  // namespace bhahma::aws

#endif  // BHAHMA_BROWSER_AWS_AWS_MODE_H_
