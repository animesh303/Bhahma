// Copyright 2026 The Bhahma Authors.
//
// UpdateNotifier (PKG-R5): once a day, fetches a small static JSON manifest,
//   {"version": "160.0.2.0", "url": "https://.../releases/160.0.2.0"}
// and, when its version is newer than this build's, the app menu shows
// "Update available". Nothing is downloaded or installed (no silent
// auto-update in v1). With the check off, or no manifest URL (dev builds),
// it makes no request at all.
//
// One per browser process, started with the first window (hook patch 0012,
// through the action that opens the release page).

#ifndef BHAHMA_BROWSER_UPDATE_UPDATE_NOTIFIER_H_
#define BHAHMA_BROWSER_UPDATE_UPDATE_NOTIFIER_H_

#include <memory>
#include <optional>
#include <string>

#include "base/functional/callback.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/scoped_refptr.h"
#include "base/time/time.h"
#include "base/timer/timer.h"
#include "components/prefs/pref_change_registrar.h"
#include "url/gurl.h"

class BrowserWindowInterface;
class PrefService;

namespace actions {
class ActionItem;
}

namespace network {
class SharedURLLoaderFactory;
class SimpleURLLoader;
}  // namespace network

namespace bhahma::update {

inline constexpr base::TimeDelta kCheckInterval = base::Days(1);
// No check in the first minutes after start-up.
inline constexpr base::TimeDelta kStartupDelay = base::Minutes(5);

// A parsed manifest, or nullopt if it is not valid: version must be dotted
// numbers, url https (http only to a loopback host, for tests).
struct Manifest {
  std::string version;
  GURL url;
};
std::optional<Manifest> ParseManifest(const std::string& json);

class UpdateNotifier {
 public:
  UpdateNotifier(PrefService* local_state,
                 scoped_refptr<network::SharedURLLoaderFactory> factory);
  UpdateNotifier(const UpdateNotifier&) = delete;
  UpdateNotifier& operator=(const UpdateNotifier&) = delete;
  ~UpdateNotifier();

  // The process's notifier; created on first call (needs g_browser_process).
  static UpdateNotifier* GetOrCreate();
  static UpdateNotifier* GetIfExists();
  // Tests: replaces the process's notifier.
  static void SetForTesting(std::unique_ptr<UpdateNotifier> notifier);

  // A newer release, if the last manifest named one and checks are on.
  std::optional<Manifest> AvailableUpdate() const;

  // Checks now (if enabled and a URL is set), then runs `done`.
  void CheckNow(base::OnceClosure done);

  int requests_for_testing() const { return requests_; }

 private:
  void Schedule();
  void OnTimer();
  void OnResponse(std::optional<std::string> body);
  bool CanCheck() const;

  const raw_ptr<PrefService> local_state_;
  scoped_refptr<network::SharedURLLoaderFactory> factory_;
  PrefChangeRegistrar pref_change_;
  base::OneShotTimer timer_;
  std::unique_ptr<network::SimpleURLLoader> loader_;
  base::OnceClosure done_;
  int requests_ = 0;
};

// For the hooks. The menu item's text, "Update available: Bhahma <version>",
// or nullopt.
std::optional<std::u16string> GetUpdateMenuTitle();
// Opens the release page of the available update in a new tab.
void OpenReleasePage(BrowserWindowInterface* window);
// The action behind the menu item (IDC_BHAHMA_UPDATE_AVAILABLE). Creating it
// also starts the notifier.
std::unique_ptr<actions::ActionItem> CreateUpdateAction(
    BrowserWindowInterface* window);

}  // namespace bhahma::update

#endif  // BHAHMA_BROWSER_UPDATE_UPDATE_NOTIFIER_H_
