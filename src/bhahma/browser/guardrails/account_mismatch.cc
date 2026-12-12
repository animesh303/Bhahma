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

// The console shows the account in its navigation header, in one of these:
//   "<account name> (1111-2222-3333)" over "Role/user" (current console);
//   "Role/user @ <account name or ID>" (older console);
//   the account menu's copy-ID control, once opened.
// The known header elements are read first. If they give no name, any text
// "(1111-2222-3333)" in the top bar of the page is used, with the name before
// it, looking inside open shadow roots too, since the console's markup
// changes. Nothing below the top bar is read, so a 12-digit number in the page
// cannot raise a false warning. Returns {account, name}: the 12-digit ID and
// the account name (CONT-R6 AC3); either may be "".
const char16_t kReadConsoleAccountScript[] = uR"JS((() => {
  const ID = /(?:^|\D)(\d{4})-?(\d{4})-?(\d{4})(?:\D|$)/;
  const ID_IN_PARENS = /\s*\(\s*(\d{4})-?(\d{4})-?(\d{4})\s*\).*$/;
  const isId = text => /^\(?\s*\d{4}-?\d{4}-?\d{4}\s*\)?$/.test(text);
  const clean = text => (text || '').replace(/\s+/g, ' ').trim();
  const nameOrEmpty = name =>
      !name || isId(name) || name.includes('/') || name.length > 64 ? '' : name;

  // The document and every open shadow root in it.
  const roots = [document];
  for (let i = 0; i < roots.length; ++i) {
    for (const element of roots[i].querySelectorAll('*')) {
      if (element.shadowRoot) {
        roots.push(element.shadowRoot);
      }
    }
  }
  const query = selector => {
    for (const root of roots) {
      const found = root.querySelector(selector);
      if (found) {
        return found;
      }
    }
    return null;
  };
  const textNodes = root => {
    const nodes = [];
    const walker = document.createTreeWalker(root, NodeFilter.SHOW_TEXT);
    for (let node = walker.nextNode(); node; node = walker.nextNode()) {
      if (clean(node.nodeValue)) {
        nodes.push(node);
      }
    }
    return nodes;
  };

  // The name in a list of texts (one element's text nodes, in order).
  const nameIn = texts => {
    const all = texts.join(' ');
    const at = all.lastIndexOf(' @ ');
    if (at >= 0) {
      return nameOrEmpty(all.slice(at + 3).trim());
    }
    const index = texts.findIndex(text => ID_IN_PARENS.test(text));
    if (index >= 0) {
      const before = texts[index].replace(ID_IN_PARENS, '').trim();
      return nameOrEmpty(before || (index > 0 ? texts[index - 1] : ''));
    }
    return nameOrEmpty(texts.find(text => !text.includes('/') && !isId(text)));
  };

  let account = '';
  let name = '';
  for (const selector of ['[data-testid="awsc-nav-account-menu-button"]',
                          '[data-testid="awsc-copy-accountid"]',
                          '#nav-usernameMenu']) {
    const element = query(selector);
    if (!element) {
      continue;
    }
    const texts = textNodes(element).map(node => clean(node.nodeValue));
    const match = ID.exec(texts.join(' '));
    if (match && !account) {
      account = match[1] + match[2] + match[3];
    }
    if (!name && selector !== '[data-testid="awsc-copy-accountid"]') {
      name = nameIn(texts);
    }
  }

  if (!name) {
    // Fallback: "(1111-2222-3333)" in the top bar, the name before it.
    for (const root of roots) {
      const nodes = textNodes(root);
      for (let i = 0; i < nodes.length; ++i) {
        const text = clean(nodes[i].nodeValue);
        const match = ID_IN_PARENS.exec(text);
        const parent = nodes[i].parentElement;
        if (!match || !parent) {
          continue;
        }
        const box = parent.getBoundingClientRect();
        if (box.height === 0 || box.top < 0 || box.top > 150) {
          continue;
        }
        const before = text.replace(ID_IN_PARENS, '').trim();
        const found =
            nameOrEmpty(before || (i > 0 ? clean(nodes[i - 1].nodeValue) : ''));
        if (found) {
          name = found;
          if (!account) {
            account = match[1] + match[2] + match[3];
          }
          break;
        }
      }
      if (name) {
        break;
      }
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
