// Copyright 2026 The Bhahma Authors.

#include "bhahma/browser/ui/webui/ntp/ntp_handler.h"

#include <utility>

#include "base/strings/utf_string_conversions.h"
#include "chrome/browser/history/top_sites_factory.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/sessions/tab_restore_service_factory.h"
#include "chrome/browser/ui/browser_live_tab_context.h"
#include "components/history/core/browser/top_sites.h"
#include "components/sessions/core/live_tab_context.h"
#include "components/sessions/core/serialized_navigation_entry.h"
#include "components/sessions/core/session_id.h"
#include "components/sessions/core/tab_restore_service.h"
#include "components/sessions/core/tab_restore_types.h"
#include "content/public/browser/web_contents.h"
#include "ui/base/mojom/window_open_disposition.mojom.h"
#include "url/gurl.h"

namespace bhahma::ntp {
namespace {

constexpr size_t kMaxShortcuts = 8;
constexpr size_t kMaxClosed = 5;

const sessions::tab_restore::Tab* FirstTab(
    const sessions::tab_restore::Entry& entry) {
  using sessions::tab_restore::Type;
  switch (entry.type) {
    case Type::TAB:
      return static_cast<const sessions::tab_restore::Tab*>(&entry);
    case Type::WINDOW: {
      const auto& tabs =
          static_cast<const sessions::tab_restore::Window&>(entry).tabs;
      return tabs.empty() ? nullptr : tabs.front().get();
    }
    case Type::GROUP: {
      const auto& tabs =
          static_cast<const sessions::tab_restore::Group&>(entry).tabs;
      return tabs.empty() ? nullptr : tabs.front().get();
    }
    case Type::SPLIT: {
      const auto& tabs =
          static_cast<const sessions::tab_restore::Split&>(entry).tabs;
      return tabs.empty() ? nullptr : tabs.front().get();
    }
  }
  return nullptr;
}

int TabCount(const sessions::tab_restore::Entry& entry) {
  using sessions::tab_restore::Type;
  switch (entry.type) {
    case Type::TAB:
      return 1;
    case Type::WINDOW:
      return static_cast<int>(
          static_cast<const sessions::tab_restore::Window&>(entry).tabs.size());
    case Type::GROUP:
      return static_cast<int>(
          static_cast<const sessions::tab_restore::Group&>(entry).tabs.size());
    case Type::SPLIT:
      return static_cast<int>(
          static_cast<const sessions::tab_restore::Split&>(entry).tabs.size());
  }
  return 0;
}

}  // namespace

NtpHandler::NtpHandler(Profile* profile,
                       content::WebContents* web_contents,
                       mojo::PendingReceiver<mojom::PageHandler> receiver)
    : profile_(profile),
      web_contents_(web_contents),
      receiver_(this, std::move(receiver)) {}

NtpHandler::~NtpHandler() = default;

void NtpHandler::GetShortcuts(GetShortcutsCallback callback) {
  scoped_refptr<history::TopSites> top_sites =
      TopSitesFactory::GetForProfile(profile_);
  if (!top_sites) {
    std::move(callback).Run({});
    return;
  }
  top_sites->GetMostVisitedURLs(base::BindOnce(&NtpHandler::OnMostVisited,
                                               weak_factory_.GetWeakPtr(),
                                               std::move(callback)));
}

void NtpHandler::OnMostVisited(GetShortcutsCallback callback,
                               const history::MostVisitedURLList& urls) {
  std::vector<mojom::ShortcutPtr> shortcuts;
  for (const history::MostVisitedURL& visited : urls) {
    if (shortcuts.size() == kMaxShortcuts) {
      break;
    }
    if (!visited.url.SchemeIsHTTPOrHTTPS()) {
      continue;
    }
    auto shortcut = mojom::Shortcut::New();
    shortcut->url = visited.url.spec();
    shortcut->title = visited.title.empty()
                          ? visited.url.host()
                          : base::UTF16ToUTF8(visited.title);
    shortcuts.push_back(std::move(shortcut));
  }
  std::move(callback).Run(std::move(shortcuts));
}

void NtpHandler::GetRecentlyClosed(GetRecentlyClosedCallback callback) {
  std::vector<mojom::ClosedEntryPtr> out;
  sessions::TabRestoreService* service =
      TabRestoreServiceFactory::GetForProfile(profile_);
  if (service) {
    // Entries from the previous session load on demand; this answer has what
    // is already in memory (this session's closed tabs).
    service->LoadTabsFromLastSession();
    for (const auto& entry : service->entries()) {
      if (out.size() == kMaxClosed) {
        break;
      }
      const sessions::tab_restore::Tab* tab = FirstTab(*entry);
      if (!tab || tab->navigations.empty()) {
        continue;
      }
      const sessions::SerializedNavigationEntry& nav =
          tab->navigations[tab->normalized_navigation_index()];
      auto closed = mojom::ClosedEntry::New();
      closed->id = entry->id.id();
      closed->url = nav.virtual_url().spec();
      closed->title = nav.title().empty() ? nav.virtual_url().spec()
                                          : base::UTF16ToUTF8(nav.title());
      closed->tab_count = TabCount(*entry);
      out.push_back(std::move(closed));
    }
  }
  std::move(callback).Run(std::move(out));
}

void NtpHandler::RestoreClosed(int32_t id) {
  sessions::TabRestoreService* service =
      TabRestoreServiceFactory::GetForProfile(profile_);
  if (!service) {
    return;
  }
  // Only ids the service knows; the page cannot name anything else.
  for (const auto& entry : service->entries()) {
    if (entry->id.id() == id) {
      service->RestoreEntryById(
          BrowserLiveTabContext::FindContextForWebContents(web_contents_),
          entry->id, ui::mojom::WindowOpenDisposition::kUnknown);
      return;
    }
  }
}

}  // namespace bhahma::ntp
