// Copyright 2026 The Bhahma Authors.
//
// AWS containers (CONT-R3, specs/05-aws-containers). A container is an AWS CLI
// profile bound to its own on-disk StoragePartition: domain "bhahma-ct",
// partition name = the container id. A tab is in a container exactly when its
// SiteInstance is fixed to such a partition, so the container travels with
// popups and new tabs through hook patches 0005 and 0006, and needs no
// separate per-tab record. The registry (id -> profile, colour) is the
// profile pref bhahma.aws.containers.
//
// The service exists only while AWS mode is on, and only for regular
// profiles: an incognito window never opens a container.

#ifndef BHAHMA_BROWSER_CONTAINERS_CONTAINER_SERVICE_H_
#define BHAHMA_BROWSER_CONTAINERS_CONTAINER_SERVICE_H_

#include <optional>
#include <string>
#include <vector>

#include "base/functional/callback_forward.h"
#include "base/memory/raw_ref.h"
#include "base/no_destructor.h"
#include "chrome/browser/profiles/profile_keyed_service_factory.h"
#include "components/keyed_service/core/keyed_service.h"
#include "content/public/browser/storage_partition_config.h"
#include "url/gurl.h"

class BrowserWindowInterface;
class Profile;

namespace content {
class BrowserContext;
class WebContents;
}  // namespace content

namespace bhahma::containers {

// The StoragePartition domain of every container (shared with patches 0005
// and 0006, which match on it).
inline constexpr char kPartitionDomain[] = "bhahma-ct";

struct Container {
  std::string id;       // "c<N>", never reused.
  std::string profile;  // AWS CLI profile name.
  std::string color;    // Colour name (CONT-R6), may be empty.
  // The name the user gave it in bhahma://settings/aws (CONT-R7), may be
  // empty.
  std::string name;
  // The account name or alias the console header showed in this container's
  // tabs (CONT-R6 AC3), may be empty.
  std::string account_name;
  bool operator==(const Container&) const = default;
};

// The container id of `contents`, or nullopt for a normal tab.
std::optional<std::string> ContainerIdForContents(
    content::WebContents* contents);

class ContainerService : public KeyedService {
 public:
  explicit ContainerService(Profile* profile);
  ContainerService(const ContainerService&) = delete;
  ContainerService& operator=(const ContainerService&) = delete;
  ~ContainerService() override;

  std::vector<Container> GetContainers() const;
  std::optional<Container> Find(const std::string& id) const;
  std::optional<Container> FindForProfile(const std::string& profile) const;
  // The container for AWS profile `profile`, created if there is none.
  Container EnsureForProfile(const std::string& profile);

  content::StoragePartitionConfig PartitionConfig(const std::string& id) const;

  // Sets a container's colour (CONT-R7): one of kBandColorNames, or empty for
  // the profile's bhahma_color / account hash. Returns false for an unknown
  // container or colour. Open tabs redraw.
  bool SetColor(const std::string& id, const std::string& color);

  // Sets the name the user gave a container; empty clears it. At most 64
  // characters are kept. Returns false for an unknown container. Open tabs
  // redraw.
  bool SetName(const std::string& id, const std::string& name);
  // Records the account name the console showed in the container's tabs.
  // Returns false for an unknown container.
  bool SetAccountName(const std::string& id, const std::string& account_name);

  // Clears everything the container stores (cookies, storage, cache), so its
  // tabs are signed out. The container stays. `done` runs when finished.
  void ClearData(const std::string& id, base::OnceClosure done);

  // Deletes a container: closes its tabs, clears its data now, removes it
  // from the registry and removes its partition directory at the next start.
  // `done` runs once the data is cleared. Returns false for an unknown id.
  bool Delete(const std::string& id, base::OnceClosure done);

  // Re-reads every open container tab's profile and environment, after the
  // environment rules change.
  void RefreshTabs() { UpdateTabs(std::string()); }

  // Opens `url` in a new tab of `window` in container `id`. Returns null if
  // there is no such container.
  content::WebContents* OpenTab(BrowserWindowInterface* window,
                                const std::string& id,
                                const GURL& url,
                                bool foreground = true);

 private:
  // Re-reads every open tab of container `id` (all of them when empty).
  void UpdateTabs(const std::string& id);
  // Sets string `key` of container `id` to `value`, redrawing its tabs when
  // it changed. False for an unknown container.
  bool SetField(const std::string& id, const char* key, std::string value);
  // Removes the directories of containers deleted in an earlier run.
  void RemovePendingDirectories();

  const raw_ref<Profile> profile_;
};

class ContainerServiceFactory : public ProfileKeyedServiceFactory {
 public:
  // Null while AWS mode is off and for off-the-record profiles.
  static ContainerService* GetForProfile(Profile* profile);
  static ContainerServiceFactory* GetInstance();

 private:
  friend base::NoDestructor<ContainerServiceFactory>;
  ContainerServiceFactory();
  ~ContainerServiceFactory() override;

  std::unique_ptr<KeyedService> BuildServiceInstanceForBrowserContext(
      content::BrowserContext* context) const override;
  // Created with the profile, so deleted containers' directories go before
  // anything can load them, whether or not AWS mode is on.
  bool ServiceIsCreatedWithBrowserContext() const override;
};

}  // namespace bhahma::containers

#endif  // BHAHMA_BROWSER_CONTAINERS_CONTAINER_SERVICE_H_
