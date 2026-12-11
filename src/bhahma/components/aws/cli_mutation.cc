// Copyright 2026 The Bhahma Authors.

#include "bhahma/components/aws/cli_mutation.h"

#include <algorithm>
#include <array>

namespace bhahma::aws {
namespace {

// AWS CLI v2 global options that take a value. Others are flags.
constexpr std::array<std::string_view, 11> kValueOptions = {
    "--profile",          "--region",          "--output",
    "--query",            "--endpoint-url",    "--color",
    "--ca-bundle",        "--cli-read-timeout", "--cli-connect-timeout",
    "--cli-binary-format", "--cli-auto-prompt-mode",
};

constexpr std::array<std::string_view, 15> kMutatingVerbs = {
    "delete", "terminate", "put",          "update", "remove",
    "create", "modify",    "stop",         "reboot", "detach",
    "disassociate", "revoke", "purge",     "deploy", "execute",
};

bool Contains(auto& list, std::string_view value) {
  return std::find(list.begin(), list.end(), value) != list.end();
}

std::string ToLowerAscii(std::string_view text) {
  std::string out(text);
  for (char& c : out) {
    if (c >= 'A' && c <= 'Z') {
      c = static_cast<char>(c - 'A' + 'a');
    }
  }
  return out;
}

}  // namespace

CliCommand ParseCliCommand(const std::vector<std::string>& argv) {
  CliCommand command;
  size_t i = 0;
  if (i < argv.size() && ToLowerAscii(argv[i]) == "aws") {
    ++i;
  }
  for (; i < argv.size(); ++i) {
    std::string_view arg = argv[i];
    if (arg.starts_with("--")) {
      // "--region x" skips its value; "--region=x" and flags do not.
      if (arg.find('=') == std::string_view::npos &&
          Contains(kValueOptions, arg)) {
        ++i;
      }
      continue;
    }
    if (command.service.empty()) {
      command.service = ToLowerAscii(arg);
    } else {
      command.operation = ToLowerAscii(arg);
      break;
    }
  }
  return command;
}

bool IsMutating(const std::vector<std::string>& argv) {
  const CliCommand command = ParseCliCommand(argv);
  if (command.operation.empty() || command.operation == "help" ||
      (!argv.empty() && argv.back() == "help")) {
    return false;
  }

  if (command.service == "s3") {
    if (command.operation == "rm" || command.operation == "mv" ||
        command.operation == "rb") {
      return true;
    }
    if (command.operation == "sync") {
      return std::any_of(argv.begin(), argv.end(), [](const std::string& arg) {
        return arg == "--delete";
      });
    }
    return false;  // ls, cp, mb, presign, website...
  }

  const std::string_view operation = command.operation;
  const std::string_view verb = operation.substr(0, operation.find('-'));
  return Contains(kMutatingVerbs, verb);
}

}  // namespace bhahma::aws
