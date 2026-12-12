// Copyright 2026 The Bhahma Authors.

#include "bhahma/browser/guardrails/account_mismatch.h"

#include <utility>

#include "base/strings/strcat.h"
#include "base/strings/utf_string_conversions.h"
#include "chrome/browser/browser_process.h"
#include "chrome/browser/infobars/browser_infobar_manager.h"
#include "chrome/browser/infobars/infobar_spec.h"
#include "components/infobars/core/infobar_delegate.h"
#include "components/vector_icons/vector_icons.h"
#include "content/public/browser/web_contents.h"

namespace bhahma::guardrails {

namespace {
constexpr auto kIdentifier =
    infobars::InfoBarDelegate::BHAHMA_ACCOUNT_MISMATCH_INFOBAR_DELEGATE;
}  // namespace

// The console shows the account in its navigation header: the account menu
// button ("Role/user @ 1111-2222-3333", or "Role/user @ <account name>" when
// the account has a name or alias) and, once opened, the account menu's
// copy-ID control. Only these elements are read, so a 12-digit number
// elsewhere on the page cannot raise a false warning. Returns {account, name}:
// the 12-digit ID, and the name after the button's last " @ " when it is not
// an ID (CONT-R6 AC3); either may be empty.
const char16_t kReadConsoleAccountScript[] = uR"JS((() => {
  const selectors = [
    '[data-testid="awsc-nav-account-menu-button"]',
    '[data-testid="awsc-copy-accountid"]',
    '#nav-usernameMenu',
  ];
  const pattern = /(?:^|\D)(\d{4})-?(\d{4})-?(\d{4})(?:\D|$)/;
  let account = '';
  for (const selector of selectors) {
    const element = document.querySelector(selector);
    const match = element && pattern.exec(element.textContent || '');
    if (match) {
      account = match[1] + match[2] + match[3];
      break;
    }
  }
  let name = '';
  const button =
      document.querySelector('[data-testid="awsc-nav-account-menu-button"]');
  const text = button ? (button.textContent || '').replace(/\s+/g, ' ') : '';
  const at = text.lastIndexOf(' @ ');
  if (at >= 0) {
    name = text.slice(at + 3).trim();
    if (/^\d{4}-?\d{4}-?\d{4}$/.test(name) || name.length > 64) {
      name = '';
    }
  }
  return {account, name};
})())JS";

std::string FormatAccountId(std::string_view account_id) {
  if (account_id.size() != 12) {
    return std::string(account_id);
  }
  return base::StrCat({account_id.substr(0, 4), "-", account_id.substr(4, 4),
                       "-", account_id.substr(8, 4)});
}

void RegisterAccountMismatchInfoBar(infobars::BrowserInfoBarManager* manager) {
  manager->Register(
      infobars::InfoBarSpec::Builder(kIdentifier)
          .SetMessageText(u"This tab is signed in to a different AWS account "
                          u"than its container.")
          .SetIcon(vector_icons::kWarningIcon)
          .SetScope(infobars::InfoBarScope::kTab)
          .SetExpireOnNavigation(true)
          .SetIsCloseable(true)
          .Build());
}

void ShowAccountMismatchInfoBar(content::WebContents* contents,
                                std::string_view seen_account,
                                std::string_view expected_account,
                                std::string_view profile) {
  infobars::BrowserInfoBarManager* manager =
      infobars::BrowserInfoBarManager::From(g_browser_process);
  if (!manager || !contents) {
    return;
  }
  manager->Hide(contents, kIdentifier);
  infobars::InfoBarShowParams params;
  params.message_text = base::UTF8ToUTF16(base::StrCat(
      {"This tab is signed in to account ", FormatAccountId(seen_account),
       ", but the container is for ", FormatAccountId(expected_account), " (",
       profile, ")."}));
  manager->Show(contents, kIdentifier, std::move(params));
}

void HideAccountMismatchInfoBar(content::WebContents* contents) {
  if (infobars::BrowserInfoBarManager* manager =
          infobars::BrowserInfoBarManager::From(g_browser_process);
      manager && contents) {
    manager->Hide(contents, kIdentifier);
  }
}

}  // namespace bhahma::guardrails
