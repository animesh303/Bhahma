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
// button ("<account name> (1111-2222-3333)" over "Role/user", or in older
// consoles "Role/user @ <account name or ID>") and, once opened, the account
// menu's copy-ID control. Only these elements are read, so a 12-digit number
// elsewhere on the page cannot raise a false warning. Returns {account, name}:
// the 12-digit ID, and the account name the button shows (CONT-R6 AC3);
// either may be empty.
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
  // The account name, in the button's two layouts:
  //   "<account name> (1111-2222-3333)" over "Role/user" (current console);
  //   "Role/user @ <account name or ID>" (older console).
  // An ID in its place, or anything over 64 characters, is not a name.
  const isId = text => /^\(?\s*\d{4}-?\d{4}-?\d{4}\s*\)?$/.test(text);
  let name = '';
  const button =
      document.querySelector('[data-testid="awsc-nav-account-menu-button"]');
  if (button) {
    const leaves = [];
    const walker = document.createTreeWalker(button, NodeFilter.SHOW_TEXT);
    for (let node = walker.nextNode(); node; node = walker.nextNode()) {
      const text = (node.nodeValue || '').replace(/\s+/g, ' ').trim();
      if (text) {
        leaves.push(text);
      }
    }
    const all = leaves.join(' ');
    const at = all.lastIndexOf(' @ ');
    const idInParens = /\s*\(\s*\d{4}-?\d{4}-?\d{4}\s*\).*$/;
    if (at >= 0) {
      name = all.slice(at + 3).trim();
    } else {
      // The text node with "(<ID>)": the name is before the ID in it, or in
      // the node just before it. "Role/user" nodes are never the name.
      const index = leaves.findIndex(text => idInParens.test(text));
      if (index >= 0) {
        name = leaves[index].replace(idInParens, '').trim();
        if (!name && index > 0) {
          name = leaves[index - 1];
        }
      } else {
        name = leaves.find(text => !text.includes('/') && !isId(text)) || '';
      }
      if (name.includes('/')) {
        name = '';
      }
    }
    if (isId(name) || name.length > 64) {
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
