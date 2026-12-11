// Copyright 2026 The Bhahma Authors.
//
// The browser side of the console guard (GUARD-R3). The guard itself is the
// console_guard component extension (resources/extensions/console_guard),
// loaded while AWS mode and bhahma.aws.guardrails are on. Its content script
// runs on AWS console hosts and asks its service worker for the tab's guard
// context, which this file publishes into the extension's in-memory
// chrome.storage.session under "tab:<tab id>".
//
// The seam for containers (CONT-T6+): when a tab is put in a container, the
// container code calls SetConsoleGuardContext() with the profile's details
// and its environment (GUARD-R1); it passes nullopt when the tab leaves the
// container. A tab without a context, or with a non-prod one, is not guarded.
// Nothing here reads ~/.aws or holds credentials.

#ifndef BHAHMA_BROWSER_GUARDRAILS_CONSOLE_GUARD_H_
#define BHAHMA_BROWSER_GUARDRAILS_CONSOLE_GUARD_H_

#include <optional>
#include <string>
#include <vector>

#include "base/values.h"

class Profile;

namespace content {
class BrowserContext;
class WebContents;
}  // namespace content

namespace bhahma::aws {
struct AwsProfile;
}

namespace bhahma::guardrails {

inline constexpr char kConsoleGuardExtensionId[] =
    "beckmnchmeakijobaheiepfhfknkjdpb";

struct ConsoleGuardContext {
  // "prod", "staging", "dev" or "unknown" (GUARD-R1). Only prod is guarded.
  std::string env;
  std::string profile;        // AWS CLI profile name.
  std::string account_id;     // 12 digits, may be empty.
  std::string account_alias;  // May be empty.
  std::string region;         // The profile's region, may be empty.

  // What the user types to unlock a destructive button: the account alias
  // if known, else the profile name.
  std::string ConfirmPhrase() const;
  base::DictValue ToValue() const;

  bool operator==(const ConsoleGuardContext&) const = default;
};

// Convenience for the container code: the context for an AWS CLI profile.
ConsoleGuardContext ContextForAwsProfile(const aws::AwsProfile& profile,
                                         std::string env,
                                         std::string account_alias = {});

// Sets or clears (nullopt) the guard context of `web_contents`' tab, and
// publishes it to the console guard extension.
void SetConsoleGuardContext(content::WebContents* web_contents,
                            std::optional<ConsoleGuardContext> context);
const ConsoleGuardContext* GetConsoleGuardContext(
    content::WebContents* web_contents);

// Publishes every open tab's context of `profile` again. The extension's
// session storage is emptied whenever it unloads, so the component-extension
// manager calls this each time it adds the console guard.
void PublishAllConsoleGuardContexts(Profile* profile);

// The guard's local diagnostics (AC2), newest last, for bhahma://settings/aws.
// Empty while the extension is not loaded.
std::vector<std::string> GetConsoleGuardDiagnostics(
    content::BrowserContext* context);

}  // namespace bhahma::guardrails

#endif  // BHAHMA_BROWSER_GUARDRAILS_CONSOLE_GUARD_H_
