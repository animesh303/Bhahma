// Copyright 2026 The Bhahma Authors.
//
// The container-account mismatch warning (GUARD-R5): an infobar on a
// container tab whose console page is signed in to a different account than
// the container's profile. Hook patch 0022 adds the infobar identifier and
// calls RegisterAccountMismatchInfoBar() from Chromium's infobar registry;
// ContainerTabHelper detects the mismatch and calls Show.

#ifndef BHAHMA_BROWSER_GUARDRAILS_ACCOUNT_MISMATCH_H_
#define BHAHMA_BROWSER_GUARDRAILS_ACCOUNT_MISMATCH_H_

#include <string>
#include <string_view>

namespace content {
class WebContents;
}

namespace infobars {
class BrowserInfoBarManager;
}

namespace bhahma::guardrails {

// Isolated-world script that returns {account, name}: the 12-digit account
// ID the console's navigation header shows and the account name or alias it
// shows instead of the ID, each "" if not found (fail open: a console markup
// change only means no warning and no name).
extern const char16_t kReadConsoleAccountScript[];

// "111122223333" -> "1111-2222-3333"; other strings unchanged.
std::string FormatAccountId(std::string_view account_id);

// Hook (patch 0022).
void RegisterAccountMismatchInfoBar(infobars::BrowserInfoBarManager* manager);

// Shows the warning on `contents`, replacing an earlier one.
void ShowAccountMismatchInfoBar(content::WebContents* contents,
                                std::string_view seen_account,
                                std::string_view expected_account,
                                std::string_view profile);
void HideAccountMismatchInfoBar(content::WebContents* contents);

}  // namespace bhahma::guardrails

#endif  // BHAHMA_BROWSER_GUARDRAILS_ACCOUNT_MISMATCH_H_
