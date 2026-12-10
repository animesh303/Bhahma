// Copyright 2026 The Bhahma Authors.

#include "bhahma/components/aws/aws_config_parser.h"

#include <algorithm>
#include <map>
#include <optional>
#include <utility>

#include "bhahma/components/aws/arn.h"

namespace bhahma::aws {

namespace {

constexpr std::string_view kUtf8Bom = "\xEF\xBB\xBF";

bool IsAsciiWhitespace(char c) {
  return c == ' ' || c == '\t' || c == '\r' || c == '\f' || c == '\v';
}

std::string_view Trim(std::string_view s) {
  while (!s.empty() && IsAsciiWhitespace(s.front())) {
    s.remove_prefix(1);
  }
  while (!s.empty() && IsAsciiWhitespace(s.back())) {
    s.remove_suffix(1);
  }
  return s;
}

std::string ToLowerAscii(std::string_view s) {
  std::string out(s);
  std::transform(out.begin(), out.end(), out.begin(), [](char c) {
    return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
  });
  return out;
}

// If `s` is "<word><whitespace><rest>", returns trimmed <rest>.
std::optional<std::string_view> StripWordPrefix(std::string_view s,
                                                std::string_view word) {
  if (s.size() <= word.size() || s.substr(0, word.size()) != word ||
      !IsAsciiWhitespace(s[word.size()])) {
    return std::nullopt;
  }
  return Trim(s.substr(word.size()));
}

enum class SectionKind { kProfile, kSsoSession, kIgnored };

struct Section {
  SectionKind kind = SectionKind::kIgnored;
  std::string name;
  std::map<std::string, std::string> values;  // Lowercased keys.
};

std::string Get(const Section& section, const char* key) {
  auto it = section.values.find(key);
  return it == section.values.end() ? std::string() : it->second;
}

std::string LineRef(size_t line_number) {
  return "line " + std::to_string(line_number) + ": ";
}

AwsProfile BuildProfile(const Section& section,
                        const std::vector<AwsSsoSession>& sso_sessions,
                        std::vector<std::string>& warnings) {
  AwsProfile profile;
  profile.name = section.name;
  profile.region = Get(section, "region");
  profile.role_arn = Get(section, "role_arn");
  profile.source_profile = Get(section, "source_profile");
  profile.sso_session = Get(section, "sso_session");
  profile.sso_start_url = Get(section, "sso_start_url");
  profile.sso_region = Get(section, "sso_region");
  profile.env_hint = ToLowerAscii(Get(section, "bhahma_env"));
  profile.color_hint = ToLowerAscii(Get(section, "bhahma_color"));

  const std::string sso_account_id = Get(section, "sso_account_id");
  const std::string sso_role_name = Get(section, "sso_role_name");

  if (!profile.sso_session.empty()) {
    auto it = std::find_if(sso_sessions.begin(), sso_sessions.end(),
                           [&](const AwsSsoSession& s) {
                             return s.name == profile.sso_session;
                           });
    if (it == sso_sessions.end()) {
      warnings.push_back("profile '" + profile.name +
                         "' references missing [sso-session " +
                         profile.sso_session + "]");
    } else {
      // The sso-session block is authoritative for these, as in the CLI.
      profile.sso_start_url = it->start_url;
      profile.sso_region = it->region;
    }
  }

  if (!sso_account_id.empty() || !profile.sso_session.empty() ||
      !profile.sso_start_url.empty()) {
    profile.type = AwsProfileType::kSso;
    profile.account_id = sso_account_id;
    profile.role_name = sso_role_name;
  } else if (!profile.role_arn.empty()) {
    profile.type = AwsProfileType::kAssumeRole;
  } else if (!Get(section, "credential_process").empty()) {
    profile.type = AwsProfileType::kCredentialProcess;
  } else if (!Get(section, "aws_access_key_id").empty()) {
    profile.type = AwsProfileType::kStaticKeys;
  }

  // An assume-role profile's account and role come from its role_arn. For SSO
  // profiles that also set role_arn (role chaining), sso_* already describe the
  // first hop; the role_arn is the identity the console will show, so prefer it.
  if (!profile.role_arn.empty()) {
    std::optional<Arn> arn = ParseArn(profile.role_arn);
    if (arn && arn->service == "iam" && arn->resource_type == "role") {
      profile.account_id = arn->account_id;
      const size_t slash = arn->resource_id.rfind('/');
      profile.role_name = slash == std::string::npos
                              ? arn->resource_id
                              : arn->resource_id.substr(slash + 1);
    } else {
      warnings.push_back("profile '" + profile.name +
                         "' has an invalid role_arn: " + profile.role_arn);
    }
  }
  return profile;
}

}  // namespace

const AwsProfile* AwsConfig::FindProfile(std::string_view name) const {
  auto it = std::find_if(profiles.begin(), profiles.end(),
                         [&](const AwsProfile& p) { return p.name == name; });
  return it == profiles.end() ? nullptr : &*it;
}

AwsConfig ParseAwsConfig(std::string_view contents) {
  AwsConfig config;
  if (contents.substr(0, kUtf8Bom.size()) == kUtf8Bom) {
    contents.remove_prefix(kUtf8Bom.size());
  }

  // Sections in first-seen order; duplicates merge into the first occurrence.
  std::vector<Section> sections;
  Section* current = nullptr;  // Null outside any section or in an ignored one.
  bool in_any_section = false;
  bool current_has_key = false;

  size_t line_number = 0;
  while (!contents.empty()) {
    ++line_number;
    const size_t eol = contents.find('\n');
    std::string_view raw = contents.substr(0, eol);
    contents.remove_prefix(eol == std::string_view::npos ? contents.size()
                                                         : eol + 1);
    const std::string_view line = Trim(raw);

    if (line.empty() || line.front() == '#' || line.front() == ';') {
      continue;
    }

    // Indented lines continue the previous key's value: nested sub-values such
    // as "s3 =\n  max_concurrent_requests = 20". Bhahma does not use them.
    if (IsAsciiWhitespace(raw.front()) && current_has_key) {
      continue;
    }

    if (line.front() == '[') {
      current = nullptr;
      in_any_section = true;
      current_has_key = false;
      if (line.back() != ']') {
        config.warnings.push_back(LineRef(line_number) +
                                  "malformed section header");
        continue;
      }
      const std::string_view inner = Trim(line.substr(1, line.size() - 2));

      SectionKind kind = SectionKind::kIgnored;
      std::string_view name;
      if (inner == "default") {
        kind = SectionKind::kProfile;
        name = "default";
      } else if (auto profile = StripWordPrefix(inner, "profile")) {
        kind = SectionKind::kProfile;
        name = *profile;
      } else if (auto session = StripWordPrefix(inner, "sso-session")) {
        kind = SectionKind::kSsoSession;
        name = *session;
      } else if (!StripWordPrefix(inner, "services")) {
        config.warnings.push_back(
            LineRef(line_number) + "section [" + std::string(inner) +
            "] ignored: profiles in the config file need the 'profile ' prefix");
      }
      if (kind == SectionKind::kIgnored) {
        continue;
      }
      if (name.empty()) {
        config.warnings.push_back(LineRef(line_number) +
                                  "section has an empty name");
        continue;
      }

      auto existing = std::find_if(sections.begin(), sections.end(),
                                   [&](const Section& s) {
                                     return s.kind == kind && s.name == name;
                                   });
      if (existing != sections.end()) {
        config.warnings.push_back(LineRef(line_number) + "section [" +
                                  std::string(inner) +
                                  "] appears more than once; later values win");
        current = &*existing;
      } else {
        sections.push_back(Section{kind, std::string(name), {}});
        current = &sections.back();
      }
      continue;
    }

    // "key = value" or "key: value"; the first delimiter wins, so values may
    // contain both (e.g. role_arn = arn:aws:iam::...).
    const size_t delimiter = line.find_first_of("=:");
    if (delimiter == std::string_view::npos || delimiter == 0) {
      config.warnings.push_back(LineRef(line_number) +
                                "expected 'key = value'");
      continue;
    }
    if (!current) {
      // Values of ignored sections are skipped silently; values before the
      // first section header are an error in the CLI too.
      if (!in_any_section) {
        config.warnings.push_back(LineRef(line_number) +
                                  "value outside of any section");
      }
      continue;
    }
    current->values[ToLowerAscii(Trim(line.substr(0, delimiter)))] =
        std::string(Trim(line.substr(delimiter + 1)));
    current_has_key = true;
  }

  // Sessions first, so profiles can resolve sso_session references.
  for (const Section& section : sections) {
    if (section.kind == SectionKind::kSsoSession) {
      config.sso_sessions.push_back(AwsSsoSession{
          section.name, Get(section, "sso_start_url"),
          Get(section, "sso_region")});
    }
  }
  for (const Section& section : sections) {
    if (section.kind == SectionKind::kProfile) {
      config.profiles.push_back(
          BuildProfile(section, config.sso_sessions, config.warnings));
    }
  }
  for (const AwsProfile& profile : config.profiles) {
    if (!profile.source_profile.empty() &&
        !config.FindProfile(profile.source_profile)) {
      config.warnings.push_back("profile '" + profile.name +
                                "' has source_profile '" +
                                profile.source_profile +
                                "', which is not in this file (it may be in "
                                "the credentials file)");
    }
  }
  return config;
}

}  // namespace bhahma::aws
