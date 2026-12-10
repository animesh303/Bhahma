// Copyright 2026 The Bhahma Authors.
//
// Data model for AWS CLI profiles read from ~/.aws/config (CONT-R2).
// Bhahma never reads ~/.aws/credentials or SSO token caches (constraint C5).

#ifndef BHAHMA_COMPONENTS_AWS_AWS_PROFILE_H_
#define BHAHMA_COMPONENTS_AWS_AWS_PROFILE_H_

#include <string>

namespace bhahma::aws {

// How the AWS CLI obtains credentials for a profile, as far as the config file
// shows. Static keys normally live in ~/.aws/credentials, which Bhahma does not
// read; such profiles appear as kOther.
enum class AwsProfileType {
  kOther,
  kSso,                // sso_session / sso_start_url / sso_account_id.
  kAssumeRole,         // role_arn (+ source_profile or credential_source).
  kCredentialProcess,  // credential_process.
  kStaticKeys,         // aws_access_key_id written in the config file.
};

struct AwsProfile {
  std::string name;  // "default" for [default] and [profile default].
  AwsProfileType type = AwsProfileType::kOther;

  std::string region;      // Profile "region" key; may be empty.
  std::string account_id;  // From sso_account_id, else parsed from role_arn.
  std::string role_name;   // From sso_role_name, else the role_arn's role name.

  std::string role_arn;
  std::string source_profile;
  std::string sso_session;    // Name of the [sso-session ...] it references.
  std::string sso_start_url;  // Resolved through sso_session when present.
  std::string sso_region;     // Resolved through sso_session when present.

  // Bhahma extensions (GUARD-R1, CONT-R6). Lowercased, otherwise raw: the
  // classifier and colour code validate them.
  std::string env_hint;    // "bhahma_env".
  std::string color_hint;  // "bhahma_color".

  bool operator==(const AwsProfile&) const = default;
};

struct AwsSsoSession {
  std::string name;
  std::string start_url;   // "sso_start_url".
  std::string region;      // "sso_region".

  bool operator==(const AwsSsoSession&) const = default;
};

}  // namespace bhahma::aws

#endif  // BHAHMA_COMPONENTS_AWS_AWS_PROFILE_H_
