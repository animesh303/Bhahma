// Copyright 2026 The Bhahma Authors.

#include "bhahma/components/aws/cli_args.h"

#include <utility>

namespace bhahma::aws {
namespace {

bool IsSpace(char c) {
  return c == ' ' || c == '\t' || c == '\n' || c == '\r';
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

bool MentionsSecret(std::string_view lower_name) {
  return lower_name.find("secret") != std::string_view::npos ||
         lower_name.find("password") != std::string_view::npos ||
         lower_name.find("token") != std::string_view::npos;
}

// True for an option whose value must not be stored, e.g. "--secret-string",
// "--master-user-password", "--session-token", "--cli-input-json". `lower_option` includes the dashes.
bool IsSecretOption(std::string_view lower_option) {
  if (!lower_option.starts_with("--")) {
    return false;
  }
  const std::string_view name = lower_option.substr(2);
  return MentionsSecret(name) || name == "cli-input-json" ||
         name == "cli-input-yaml";
}

bool IsKeyIdChar(char c) {
  return (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
}

// Replaces every AKIA/ASIA access key ID in `arg` with kRedacted.
std::string RedactKeyIds(std::string_view arg) {
  constexpr size_t kKeyIdLength = 20;
  std::string out;
  size_t i = 0;
  while (i < arg.size()) {
    const std::string_view rest = arg.substr(i);
    const bool at_boundary = i == 0 || !IsKeyIdChar(arg[i - 1]);
    if (at_boundary && rest.size() >= kKeyIdLength &&
        (rest.starts_with("AKIA") || rest.starts_with("ASIA"))) {
      size_t length = 4;
      while (length < rest.size() && IsKeyIdChar(rest[length])) {
        ++length;
      }
      if (length == kKeyIdLength) {
        out.append(kRedacted);
        i += kKeyIdLength;
        continue;
      }
    }
    out.push_back(arg[i++]);
  }
  return out;
}

}  // namespace

std::optional<std::vector<std::string>> TokenizeCliInput(
    std::string_view input) {
  std::vector<std::string> args;
  std::string current;
  bool in_arg = false;
  for (size_t i = 0; i < input.size(); ++i) {
    const char c = input[i];
    if (IsSpace(c)) {
      if (in_arg) {
        args.push_back(std::move(current));
        current.clear();
        in_arg = false;
      }
      continue;
    }
    in_arg = true;
    if (c == '\'') {
      const size_t end = input.find('\'', i + 1);
      if (end == std::string_view::npos) {
        return std::nullopt;
      }
      current.append(input.substr(i + 1, end - i - 1));
      i = end;
    } else if (c == '"') {
      for (++i;; ++i) {
        if (i == input.size()) {
          return std::nullopt;
        }
        if (input[i] == '"') {
          break;
        }
        if (input[i] == '\\' && i + 1 < input.size() &&
            (input[i + 1] == '"' || input[i + 1] == '\\')) {
          ++i;
        }
        current.push_back(input[i]);
      }
    } else {
      current.push_back(c);
    }
  }
  if (in_arg) {
    args.push_back(std::move(current));
  }
  return args;
}

std::optional<std::vector<std::string>> ParseAwsCommand(
    std::string_view input) {
  std::optional<std::vector<std::string>> args = TokenizeCliInput(input);
  if (!args || args->size() < 2 || ToLowerAscii((*args)[0]) != "aws") {
    return std::nullopt;
  }
  args->erase(args->begin());
  return args;
}

std::vector<std::string> RedactForHistory(
    const std::vector<std::string>& args) {
  std::vector<std::string> out;
  out.reserve(args.size());
  // Index of the "set" in "configure set", if any.
  std::optional<size_t> configure_set;
  for (size_t i = 0; i < args.size(); ++i) {
    const std::string lower = ToLowerAscii(args[i]);

    // "--secret-string=..." keeps its name.
    if (const size_t eq = lower.find('=');
        eq != std::string::npos && IsSecretOption(lower.substr(0, eq))) {
      out.push_back(args[i].substr(0, eq + 1) + std::string(kRedacted));
      continue;
    }
    // "--secret-string ..." redacts the next argument, unless it is another
    // option (the first one was a flag after all).
    if (IsSecretOption(lower)) {
      out.push_back(args[i]);
      if (i + 1 < args.size() && !args[i + 1].starts_with("--")) {
        out.emplace_back(kRedacted);
        ++i;
      }
      continue;
    }

    if (lower == "set" && i > 0 && ToLowerAscii(args[i - 1]) == "configure") {
      configure_set = i;
    } else if (configure_set && i == *configure_set + 2 &&
               MentionsSecret(ToLowerAscii(args[i - 1]))) {
      out.emplace_back(kRedacted);
      continue;
    }

    out.push_back(RedactKeyIds(args[i]));
  }
  return out;
}

}  // namespace bhahma::aws
