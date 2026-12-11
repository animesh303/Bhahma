// Copyright 2026 The Bhahma Authors.
//
// The side panel's per-container CLI command history (PANEL-R2 AC4). Entries
// are redacted with RedactForHistory() before they are kept, so nothing
// credential-looking reaches the prefs file. Pure C++20, no //base.

#ifndef BHAHMA_COMPONENTS_AWS_CLI_HISTORY_H_
#define BHAHMA_COMPONENTS_AWS_CLI_HISTORY_H_

#include <cstddef>
#include <string>
#include <vector>

namespace bhahma::aws {

// Commands kept per container (PANEL-R2 AC4).
inline constexpr size_t kMaxCliHistory = 50;

// "aws " followed by `args`, quoted so that ParseAwsCommand() gives `args`
// back unchanged: plain words as they are, anything with whitespace or quotes
// in '...' (or "..." when it contains a single quote), and '' for an empty
// argument.
std::string FormatCliCommand(const std::vector<std::string>& args);

// Puts the redacted form of `args` (as from ParseAwsCommand) at the front of
// `history`, most recent first. An identical older entry is removed, and the
// list is cut to kMaxCliHistory entries.
void AddToCliHistory(std::vector<std::string>& history,
                     const std::vector<std::string>& args);

}  // namespace bhahma::aws

#endif  // BHAHMA_COMPONENTS_AWS_CLI_HISTORY_H_
