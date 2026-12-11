// Copyright 2026 The Bhahma Authors.

#include "bhahma/browser/containers/container_service.h"

#include <algorithm>
#include <utility>

#include "base/strings/string_number_conversions.h"
#include "base/values.h"
#include "bhahma/browser/aws/aws_mode.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "components/prefs/pref_service.h"
#include "components/prefs/scoped_user_pref_update.h"
#include "content/public/browser/navigation_controller.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/site_instance.h"
#include "content/public/browser/storage_partition.h"
#include "content/public/browser/web_contents.h"
#include "ui/base/page_transition_types.h"

namespace bhahma::containers {
namespace {

std::optional<Container> FromValue(const base::Value& value) {
  const base::DictValue* dict = value.GetIfDict();
  if (!dict) {
    return std::nullopt;
  }
  const std::string* id = dict->FindString("id");
  const std::string* profile = dict->FindString("profile");
  if (!id || !profile || id->empty() || profile->empty()) {
    return std::nullopt;
  }
  const std::string* color = dict->FindString("color");
  return Container{*id, *profile, color ? *color : std::string()};
}

}  // namespace

std::optional<std::string> ContainerIdForContents(
    content::WebContents* contents) {
  if (!contents) {
    return std::nullopt;
  }
  content::RenderFrameHost* frame = contents->GetPrimaryMainFrame();
  content::StoragePartition* partition =
      frame ? frame->GetStoragePartition() : nullptr;
  if (!partition) {
    return std::nullopt;
  }
  const content::StoragePartitionConfig& config = partition->GetConfig();
  if (config.partition_domain() != kPartitionDomain ||
      config.partition_name().empty()) {
    return std::nullopt;
  }
  return config.partition_name();
}

ContainerService::ContainerService(Profile* profile) : profile_(*profile) {}
ContainerService::~ContainerService() = default;

std::vector<Container> ContainerService::GetContainers() const {
  std::vector<Container> out;
  for (const base::Value& value :
       profile_->GetPrefs()->GetList(aws::kContainersPref)) {
    if (std::optional<Container> container = FromValue(value)) {
      out.push_back(std::move(*container));
    }
  }
  return out;
}

std::optional<Container> ContainerService::Find(const std::string& id) const {
  for (Container& container : GetContainers()) {
    if (container.id == id) {
      return std::move(container);
    }
  }
  return std::nullopt;
}

std::optional<Container> ContainerService::FindForProfile(
    const std::string& profile) const {
  for (Container& container : GetContainers()) {
    if (container.profile == profile) {
      return std::move(container);
    }
  }
  return std::nullopt;
}

Container ContainerService::EnsureForProfile(const std::string& profile) {
  if (std::optional<Container> existing = FindForProfile(profile)) {
    return *existing;
  }
  // Ids are never reused, so a deleted container's partition is never picked
  // up by a new one: a counter pref keeps the next id even after deletions.
  PrefService* prefs = profile_->GetPrefs();
  int next = std::max(1, prefs->GetInteger(aws::kContainersNextIdPref));
  for (const Container& container : GetContainers()) {
    int n = 0;
    if (container.id.size() > 1 &&
        base::StringToInt(container.id.substr(1), &n) && n >= next) {
      next = n + 1;
    }
  }
  prefs->SetInteger(aws::kContainersNextIdPref, next + 1);
  Container container{"c" + base::NumberToString(next), profile, ""};
  ScopedListPrefUpdate update(prefs, aws::kContainersPref);
  update->Append(base::DictValue()
                     .Set("id", container.id)
                     .Set("profile", container.profile)
                     .Set("color", container.color));
  return container;
}

content::StoragePartitionConfig ContainerService::PartitionConfig(
    const std::string& id) const {
  return content::StoragePartitionConfig::Create(
      &profile_.get(), kPartitionDomain, id, /*in_memory=*/false);
}

content::WebContents* ContainerService::OpenTab(BrowserWindowInterface* window,
                                                const std::string& id,
                                                const GURL& url,
                                                bool foreground) {
  if (!window || !Find(id) || window->GetProfile() != &profile_.get()) {
    return nullptr;
  }
  scoped_refptr<content::SiteInstance> site_instance =
      content::SiteInstance::CreateForFixedStoragePartition(
          &profile_.get(), url, PartitionConfig(id));
  content::WebContents::CreateParams params(&profile_.get(), site_instance);
  std::unique_ptr<content::WebContents> contents =
      content::WebContents::Create(params);
  content::WebContents* raw = contents.get();
  raw->GetController().LoadURL(url, content::Referrer(),
                               ui::PAGE_TRANSITION_AUTO_TOPLEVEL,
                               std::string());
  window->GetTabStripModel()->AppendWebContents(std::move(contents),
                                                foreground);
  return raw;
}

// static
ContainerService* ContainerServiceFactory::GetForProfile(Profile* profile) {
  if (!profile || profile->IsOffTheRecord() ||
      !aws::IsAwsModeEnabled(*profile->GetPrefs())) {
    return nullptr;
  }
  return static_cast<ContainerService*>(
      GetInstance()->GetServiceForBrowserContext(profile, /*create=*/true));
}

// static
ContainerServiceFactory* ContainerServiceFactory::GetInstance() {
  static base::NoDestructor<ContainerServiceFactory> instance;
  return instance.get();
}

ContainerServiceFactory::ContainerServiceFactory()
    : ProfileKeyedServiceFactory(
          "BhahmaContainerService",
          ProfileSelections::Builder()
              .WithRegular(ProfileSelection::kOriginalOnly)
              .WithGuest(ProfileSelection::kNone)
              .WithSystem(ProfileSelection::kNone)
              .WithAshInternals(ProfileSelection::kNone)
              .Build()) {}

ContainerServiceFactory::~ContainerServiceFactory() = default;

std::unique_ptr<KeyedService>
ContainerServiceFactory::BuildServiceInstanceForBrowserContext(
    content::BrowserContext* context) const {
  return std::make_unique<ContainerService>(
      Profile::FromBrowserContext(context));
}

}  // namespace bhahma::containers
