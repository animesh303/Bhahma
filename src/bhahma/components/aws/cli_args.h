// Copyright 2026 The Bhahma Authors.
//
// Input handling for the side panel's CLI runner (PANEL-R2): turning the typed
// command into an argv without a shell, and redacting it for the history.
// Pure C++20, no //base.

#ifndef BHAHMA_COMPONENTS_AWS_CLI_ARGS_H_
#define BHAHMA_COMPONENTS_AWS_CLI_ARGS_H_

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace bhahma::aws {

// Splits `input` into arguments the way a POSIX shell would, but with no
// expansion of any kind (PANEL-R2 AC1): whitespace separates arguments,
// '...' is literal, and inside "..." only \" and \\ are escapes. A backslash
// outside quotes is literal, so Windows paths survive. Returns nullopt for an
// unterminated quote.
std::optional<std::vector<std::string>> TokenizeCliInput(std::string_view input);

// The arguments to pass to `aws` for a typed command (PANEL-R2 AC2). The
// input must start with "aws" (any case); that word is dropped, because the
// runner always starts the aws program itself. Returns nullopt for input
// that starts with anything else, has no arguments, or does not tokenize.
std::optional<std::vector<std::string>> ParseAwsCommand(std::string_view input);

// The placeholder that replaces redacted values.
inline constexpr std::string_view kRedacted = "<redacted>";

// A copy of `args` (as from ParseAwsCommand) safe to store in the command
// history (PANEL-R2 AC4). It redacts:
//   - the value of any option whose name contains secret, password or token,
//     and of --cli-input-json and --cli-input-yaml, as "--opt value" or
//     "--opt=value";
//   - the value in "configure set <name> <value>" when the name mentions
//     secret, password or token;
//   - AWS access key IDs (AKIA... or ASIA... with 16 more upper-case letters
//     or digits) anywhere in an argument.
std::vector<std::string> RedactForHistory(const std::vector<std::string>& args);

}  // namespace bhahma::aws

#endif  // BHAHMA_COMPONENTS_AWS_CLI_ARGS_H_
