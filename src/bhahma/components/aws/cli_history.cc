// Copyright 2026 The Bhahma Authors.

#include "bhahma/components/aws/cli_history.h"

#include <algorithm>
#include <string_view>

#include "bhahma/components/aws/cli_args.h"

namespace bhahma::aws {
namespace {

std::string QuoteArg(std::string_view arg) {
  if (arg.empty()) {
    return "''";
  }
  if (arg.find_first_of(" \t\r\n'\"") == std::string_view::npos) {
    return std::string(arg);
  }
  if (arg.find('\'') == std::string_view::npos) {
    return "'" + std::string(arg) + "'";
  }
  // Inside "..." only \" and \\ are escapes (TokenizeCliInput).
  std::string out = "\"";
  for (char c : arg) {
    if (c == '"' || c == '\\') {
      out.push_back('\\');
    }
    out.push_back(c);
  }
  out.push_back('"');
  return out;
}

}  // namespace

std::string FormatCliCommand(const std::vector<std::string>& args) {
  std::string out = "aws";
  for (const std::string& arg : args) {
    out.push_back(' ');
    out += QuoteArg(arg);
  }
  return out;
}

void AddToCliHistory(std::vector<std::string>& history,
                     const std::vector<std::string>& args) {
  std::string entry = FormatCliCommand(RedactForHistory(args));
  std::erase(history, entry);
  history.insert(history.begin(), std::move(entry));
  if (history.size() > kMaxCliHistory) {
    history.resize(kMaxCliHistory);
  }
}

}  // namespace bhahma::aws
