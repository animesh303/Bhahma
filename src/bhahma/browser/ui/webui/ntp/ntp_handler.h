// Copyright 2026 The Bhahma Authors.
//
// Browser side of the local NTP (NAV-R7): shortcuts from TopSites (local
// history) and recently closed entries from TabRestoreService. Nothing here
// reaches the network.

#ifndef BHAHMA_BROWSER_UI_WEBUI_NTP_NTP_HANDLER_H_
#define BHAHMA_BROWSER_UI_WEBUI_NTP_NTP_HANDLER_H_

#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#include "bhahma/browser/ui/webui/ntp/ntp.mojom.h"
#include "components/history/core/browser/history_types.h"
#include "mojo/public/cpp/bindings/receiver.h"

class Profile;

namespace content {
class WebContents;
}

namespace bhahma::ntp {

class NtpHandler : public mojom::PageHandler {
 public:
  NtpHandler(Profile* profile,
             content::WebContents* web_contents,
             mojo::PendingReceiver<mojom::PageHandler> receiver);
  NtpHandler(const NtpHandler&) = delete;
  NtpHandler& operator=(const NtpHandler&) = delete;
  ~NtpHandler() override;

  // mojom::PageHandler:
  void GetShortcuts(GetShortcutsCallback callback) override;
  void GetRecentlyClosed(GetRecentlyClosedCallback callback) override;
  void RestoreClosed(int32_t id) override;

 private:
  void OnMostVisited(GetShortcutsCallback callback,
                     const history::MostVisitedURLList& urls);

  raw_ptr<Profile> profile_;
  raw_ptr<content::WebContents> web_contents_;
  mojo::Receiver<mojom::PageHandler> receiver_;
  base::WeakPtrFactory<NtpHandler> weak_factory_{this};
};

}  // namespace bhahma::ntp

#endif  // BHAHMA_BROWSER_UI_WEBUI_NTP_NTP_HANDLER_H_
