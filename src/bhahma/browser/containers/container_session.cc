// Copyright 2026 The Bhahma Authors.

#include "bhahma/browser/containers/container_session.h"

#include "bhahma/browser/containers/container_service.h"
#include "bhahma/browser/containers/container_tab_helper.h"
#include "chrome/browser/profiles/profile.h"
#include "content/public/browser/site_instance.h"
#include "content/public/browser/web_contents.h"
#include "url/gurl.h"

namespace bhahma::containers {

std::optional<std::string> SessionContainerId(content::WebContents* tab) {
  if (!tab) {
    return std::nullopt;
  }
  // The helper is attached when the tab is created and keeps its id for the
  // tab's life, even before the first navigation commits.
  if (const ContainerTabHelper* helper =
          ContainerTabHelper::FromWebContents(tab)) {
    return helper->container_id();
  }
  return ContainerIdForContents(tab);
}

void PopulateSessionExtraData(content::WebContents* tab,
                              std::map<std::string, std::string>* extra_data) {
  if (std::optional<std::string> id = SessionContainerId(tab)) {
    (*extra_data)[kSessionExtraDataKey] = *id;
  }
}

scoped_refptr<content::SiteInstance> SiteInstanceForRestoredTab(
    Profile* profile,
    const std::map<std::string, std::string>& extra_data,
    const GURL& url) {
  const auto it = extra_data.find(kSessionExtraDataKey);
  if (it == extra_data.end()) {
    return nullptr;
  }
  ContainerService* service = ContainerServiceFactory::GetForProfile(profile);
  if (!service || !service->Find(it->second)) {
    return nullptr;
  }
  return content::SiteInstance::CreateForFixedStoragePartition(
      profile, url, service->PartitionConfig(it->second));
}

}  // namespace bhahma::containers
