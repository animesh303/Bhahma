// Copyright 2026 The Bhahma Authors.
//
// One-click console sign-in (CONT-R5). For an AWS CLI profile:
//  1. `aws configure export-credentials --profile P --format process` gives
//     temporary credentials (SSO, assume-role, credential_process). They live
//     only in this flow's memory and are wiped after use.
//  2. A POST to the AWS federation endpoint exchanges them for a sign-in
//     token (getSigninToken), so they never appear in a URL.
//  3. The federation login request is made from the browser process inside
//     the profile's container partition: its Set-Cookie headers sign the
//     container in, and the flow stops at the redirect.
//  4. The console opens in a container tab at a plain console URL.
// The sign-in token is therefore never in a tab's URL, history, session
// restore data or logs (AC3).

#ifndef BHAHMA_BROWSER_CONTAINERS_CONSOLE_SIGNIN_H_
#define BHAHMA_BROWSER_CONTAINERS_CONSOLE_SIGNIN_H_

#include <string>

#include "base/functional/callback.h"
#include "base/memory/raw_ptr.h"
#include "url/gurl.h"

class BrowserWindowInterface;

namespace content {
class WebContents;
}

namespace bhahma::containers {

enum class SignInError {
  kNone,
  kAwsModeOff,
  kUnknownProfile,
  kStaticKeys,       // AC4: long-term keys cannot be federated.
  kCliMissing,       // AWS CLI v2 is not installed.
  kSsoExpired,       // AC2: and the user chose not to run `aws sso login`.
  kCliFailed,
  kFederationFailed,
};

struct SignInResult {
  SignInError error = SignInError::kNone;
  // A user-facing explanation for errors; never contains credentials.
  std::string message;
  // The console tab on success.
  raw_ptr<content::WebContents> tab = nullptr;
};

// Asked when the SSO session has expired (AC2). Run the callback with true to
// run `aws sso login --profile P` and retry once.
using ConfirmSsoLoginCallback =
    base::OnceCallback<void(const std::string& profile,
                            base::OnceCallback<void(bool)> answer)>;
using SignInDoneCallback = base::OnceCallback<void(SignInResult)>;

// Signs in to the console for AWS CLI profile `aws_profile` and opens
// `destination` (default: the console home for the profile's region) in the
// profile's container, in `window` if it is still open.
void OpenConsole(BrowserWindowInterface* window,
                 const std::string& aws_profile,
                 ConfirmSsoLoginCallback confirm_sso_login,
                 SignInDoneCallback done,
                 const GURL& destination = GURL());

// OpenConsole() with the browser's own prompts: a question box before
// `aws sso login` (AC2) and a warning box for errors (AC4 and the rest).
void OpenConsoleFromUi(BrowserWindowInterface* window,
                       const std::string& aws_profile);

// The console home page and federation endpoint for a region (aws,
// aws-us-gov or aws-cn partition).
GURL ConsoleHomeUrl(const std::string& region);
GURL FederationEndpoint(const std::string& region);

// Tests point federation at an embedded server.
void SetFederationEndpointForTesting(const GURL& endpoint);

}  // namespace bhahma::containers

#endif  // BHAHMA_BROWSER_CONTAINERS_CONSOLE_SIGNIN_H_
