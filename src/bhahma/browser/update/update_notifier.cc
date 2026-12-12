// Copyright 2026 The Bhahma Authors.

#include "bhahma/browser/update/update_notifier.h"

#include <utility>

#include "base/functional/bind.h"
#include "base/functional/callback_helpers.h"
#include "base/json/json_reader.h"
#include "base/no_destructor.h"
#include "base/strings/utf_string_conversions.h"
#include "base/values.h"
#include "bhahma/browser/update/update_prefs.h"
#include "bhahma/components/version/bhahma_version.h"
#include "chrome/browser/browser_process.h"
#include "chrome/browser/ui/actions/chrome_action_id.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "components/prefs/pref_service.h"
#include "net/base/load_flags.h"
#include "ui/base/window_open_disposition.h"
#include "net/base/url_util.h"
#include "net/traffic_annotation/network_traffic_annotation.h"
#include "services/network/public/cpp/resource_request.h"
#include "services/network/public/cpp/shared_url_loader_factory.h"
#include "services/network/public/cpp/simple_url_loader.h"
#include "ui/actions/actions.h"

namespace bhahma::update {
namespace {

constexpr size_t kMaxManifestBytes = 16 * 1024;

constexpr net::NetworkTrafficAnnotationTag kTrafficAnnotation =
    net::DefineNetworkTrafficAnnotation("bhahma_update_check", R"(
        semantics {
          sender: "Bhahma update notifier"
          description:
            "Once a day, downloads a small static file naming the latest "
            "Bhahma release, to show 'Update available' in the app menu."
          trigger: "A daily timer, while the check is on."
          data: "None. A plain GET without cookies or credentials."
          destination: OTHER
          destination_other: "The release manifest URL of this build."
        }
        policy {
          cookies_allowed: NO
          setting:
            "bhahma://performance, 'Check for updates'. Dev builds have no "
            "manifest URL and never check."
          policy_exception_justification: "Not implemented."
        })");

std::unique_ptr<UpdateNotifier>& Instance() {
  static base::NoDestructor<std::unique_ptr<UpdateNotifier>> instance;
  return *instance;
}

bool IsAllowedReleaseUrl(const GURL& url) {
  return url.is_valid() &&
         (url.SchemeIs("https") ||
          (url.SchemeIs("http") && net::IsLocalhost(url)));
}

}  // namespace

std::optional<Manifest> ParseManifest(const std::string& json) {
  std::optional<base::DictValue> dict =
      base::JSONReader::ReadDict(json, base::JSON_PARSE_RFC);
  if (!dict) {
    return std::nullopt;
  }
  const std::string* version = dict->FindString("version");
  const std::string* url = dict->FindString("url");
  if (!version || !url || !CompareVersions(*version, *version)) {
    return std::nullopt;
  }
  Manifest manifest{*version, GURL(*url)};
  if (!IsAllowedReleaseUrl(manifest.url)) {
    return std::nullopt;
  }
  return manifest;
}

UpdateNotifier::UpdateNotifier(
    PrefService* local_state,
    scoped_refptr<network::SharedURLLoaderFactory> factory)
    : local_state_(local_state), factory_(std::move(factory)) {
  pref_change_.Init(local_state_);
  const auto reschedule = base::BindRepeating(&UpdateNotifier::Schedule,
                                              base::Unretained(this));
  pref_change_.Add(kCheckEnabledPref, reschedule);
  pref_change_.Add(kManifestUrlPref, reschedule);
  Schedule();
}

UpdateNotifier::~UpdateNotifier() = default;

// static
UpdateNotifier* UpdateNotifier::GetOrCreate() {
  if (!Instance() && g_browser_process && g_browser_process->local_state()) {
    Instance() = std::make_unique<UpdateNotifier>(
        g_browser_process->local_state(),
        g_browser_process->shared_url_loader_factory());
  }
  return Instance().get();
}

// static
UpdateNotifier* UpdateNotifier::GetIfExists() {
  return Instance().get();
}

// static
void UpdateNotifier::SetForTesting(std::unique_ptr<UpdateNotifier> notifier) {
  Instance() = std::move(notifier);
}

bool UpdateNotifier::CanCheck() const {
  return local_state_->GetBoolean(kCheckEnabledPref) &&
         GURL(local_state_->GetString(kManifestUrlPref)).is_valid();
}

std::optional<Manifest> UpdateNotifier::AvailableUpdate() const {
  if (!local_state_->GetBoolean(kCheckEnabledPref)) {
    return std::nullopt;
  }
  const std::string version = local_state_->GetString(kLatestVersionPref);
  const GURL url(local_state_->GetString(kLatestUrlPref));
  std::optional<int> order = CompareVersions(version, BhahmaVersion());
  if (!order || *order <= 0 || !IsAllowedReleaseUrl(url)) {
    return std::nullopt;
  }
  return Manifest{version, url};
}

void UpdateNotifier::Schedule() {
  timer_.Stop();
  if (!CanCheck()) {
    loader_.reset();  // Turned off: drop a request in flight too.
    return;
  }
  const base::Time last = local_state_->GetTime(kLastCheckPref);
  base::TimeDelta delay = last + kCheckInterval - base::Time::Now();
  delay = std::max(delay, kStartupDelay);
  timer_.Start(FROM_HERE, delay,
               base::BindOnce(&UpdateNotifier::OnTimer,
                              base::Unretained(this)));
}

void UpdateNotifier::OnTimer() {
  CheckNow(base::DoNothing());
}

void UpdateNotifier::CheckNow(base::OnceClosure done) {
  if (!CanCheck() || loader_) {
    std::move(done).Run();
    return;
  }
  done_ = std::move(done);
  auto request = std::make_unique<network::ResourceRequest>();
  request->url = GURL(local_state_->GetString(kManifestUrlPref));
  request->credentials_mode = network::mojom::CredentialsMode::kOmit;
  request->load_flags = net::LOAD_BYPASS_CACHE | net::LOAD_DISABLE_CACHE;
  loader_ = network::SimpleURLLoader::Create(std::move(request),
                                             kTrafficAnnotation);
  ++requests_;
  loader_->DownloadToString(
      factory_.get(),
      base::BindOnce(&UpdateNotifier::OnResponse, base::Unretained(this)),
      kMaxManifestBytes);
}

void UpdateNotifier::OnResponse(std::optional<std::string> body) {
  loader_.reset();
  local_state_->SetTime(kLastCheckPref, base::Time::Now());
  if (body) {
    if (std::optional<Manifest> manifest = ParseManifest(*body)) {
      local_state_->SetString(kLatestVersionPref, manifest->version);
      local_state_->SetString(kLatestUrlPref, manifest->url.spec());
    }
  }
  Schedule();
  if (done_) {
    std::move(done_).Run();
  }
}

std::optional<std::u16string> GetUpdateMenuTitle() {
  UpdateNotifier* notifier = UpdateNotifier::GetIfExists();
  std::optional<Manifest> update =
      notifier ? notifier->AvailableUpdate() : std::nullopt;
  if (!update) {
    return std::nullopt;
  }
  return u"Update available: Bhahma " + base::UTF8ToUTF16(update->version);
}

void OpenReleasePage(BrowserWindowInterface* window) {
  UpdateNotifier* notifier = UpdateNotifier::GetIfExists();
  std::optional<Manifest> update =
      notifier ? notifier->AvailableUpdate() : std::nullopt;
  if (window && update) {
    window->OpenGURL(update->url,
                     WindowOpenDisposition::kNewForegroundTab);
  }
}

std::unique_ptr<actions::ActionItem> CreateUpdateAction(
    BrowserWindowInterface* window) {
  UpdateNotifier::GetOrCreate();
  return actions::ActionItem::Builder(
             base::BindRepeating(
                 [](BrowserWindowInterface* window, actions::ActionItem*,
                    actions::ActionInvocationContext) {
                   OpenReleasePage(window);
                 },
                 window))
      .SetActionId(kActionBhahmaUpdateAvailable)
      .SetText(u"Update available")
      .Build();
}

}  // namespace bhahma::update
