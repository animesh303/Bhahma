// Copyright 2026 The Bhahma Authors.

#include "bhahma/browser/containers/container_service.h"

#include <algorithm>
#include <utility>

#include "base/files/file_path.h"
#include "base/files/file_util.h"
#include "base/functional/bind.h"
#include "base/functional/callback.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "base/task/thread_pool.h"
#include "base/time/time.h"
#include "base/values.h"
#include "bhahma/browser/aws/aws_mode.h"
#include "bhahma/browser/containers/container_identity.h"
#include "bhahma/browser/containers/container_tab_helper.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface_iterator.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "components/prefs/pref_service.h"
#include "components/prefs/scoped_user_pref_update.h"
#include "content/public/browser/navigation_controller.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/site_instance.h"
#include "content/public/browser/storage_partition.h"
#include "content/public/browser/web_contents.h"
#include "third_party/blink/public/common/storage_key/storage_key.h"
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
  auto get = [dict](const char* key) {
    const std::string* found = dict->FindString(key);
    return found ? *found : std::string();
  };
  return Container{*id, *profile, get("color"), get("name"),
                   get("account_name")};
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

ContainerService::ContainerService(Profile* profile) : profile_(*profile) {
  RemovePendingDirectories();
}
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
  Container container{"c" + base::NumberToString(next), profile};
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

bool ContainerService::SetColor(const std::string& id,
                                const std::string& color) {
  if (!color.empty() && !BandColorForName(color)) {
    return false;
  }
  ScopedListPrefUpdate update(profile_->GetPrefs(), aws::kContainersPref);
  for (base::Value& value : update.Get()) {
    base::DictValue* dict = value.GetIfDict();
    const std::string* value_id = dict ? dict->FindString("id") : nullptr;
    if (value_id && *value_id == id) {
      dict->Set("color", base::ToLowerASCII(color));
      UpdateTabs(id);
      return true;
    }
  }
  return false;
}

bool ContainerService::SetField(const std::string& id,
                                const char* key,
                                std::string value) {
  ScopedListPrefUpdate update(profile_->GetPrefs(), aws::kContainersPref);
  for (base::Value& item : update.Get()) {
    base::DictValue* dict = item.GetIfDict();
    const std::string* item_id = dict ? dict->FindString("id") : nullptr;
    if (item_id && *item_id == id) {
      const std::string* old = dict->FindString(key);
      if (!old || *old != value) {
        dict->Set(key, std::move(value));
        UpdateTabs(id);
      }
      return true;
    }
  }
  return false;
}

namespace {
// Trimmed, single-line, at most 64 characters.
std::string CleanName(std::string_view name) {
  std::u16string text = base::UTF8ToUTF16(name);
  base::ReplaceChars(text, u"\r\n\t", u" ", &text);
  text = std::u16string(base::TrimWhitespace(text, base::TRIM_ALL));
  if (text.size() > 64) {
    text.resize(64);
  }
  return base::UTF16ToUTF8(text);
}
}  // namespace

bool ContainerService::SetName(const std::string& id, const std::string& name) {
  return SetField(id, "name", CleanName(name));
}

bool ContainerService::SetAccountName(const std::string& id,
                                      const std::string& account_name) {
  return SetField(id, "account_name", CleanName(account_name));
}

void ContainerService::ClearData(const std::string& id,
                                 base::OnceClosure done) {
  if (!Find(id)) {
    std::move(done).Run();
    return;
  }
  // As BrowserContext::AsyncObliterateStoragePartition does for a partition
  // in use: everything except the shader cache.
  profile_->GetStoragePartition(PartitionConfig(id))
      ->ClearData(~content::StoragePartition::REMOVE_DATA_MASK_SHADER_CACHE,
                  blink::StorageKey(), base::Time(), base::Time::Max(),
                  std::move(done));
}

bool ContainerService::Delete(const std::string& id, base::OnceClosure done) {
  if (!Find(id)) {
    return false;
  }
  // Close the container's tabs first, so nothing writes to it again.
  ForEachCurrentBrowserWindowInterfaceOrderedByActivation(
      [&](BrowserWindowInterface* window) {
        if (window->GetProfile() != &profile_.get()) {
          return true;
        }
        TabStripModel* tabs = window->GetTabStripModel();
        for (int i = tabs->count() - 1; i >= 0; --i) {
          if (ContainerIdForContents(tabs->GetWebContentsAt(i)) == id) {
            tabs->CloseWebContentsAt(i, TabCloseTypes::CLOSE_NONE);
          }
        }
        return true;
      });

  content::StoragePartition* partition =
      profile_->GetStoragePartition(PartitionConfig(id));
  const base::FilePath path = partition->GetPath();
  {
    ScopedListPrefUpdate pending(profile_->GetPrefs(),
                                 aws::kContainersPendingDeletePref);
    pending->Append(path.AsUTF8Unsafe());
  }
  {
    ScopedListPrefUpdate update(profile_->GetPrefs(), aws::kContainersPref);
    update->EraseIf([&](const base::Value& value) {
      std::optional<Container> container = FromValue(value);
      return container && container->id == id;
    });
  }
  partition->ClearData(~content::StoragePartition::REMOVE_DATA_MASK_SHADER_CACHE,
                       blink::StorageKey(), base::Time(), base::Time::Max(),
                       std::move(done));
  return true;
}

void ContainerService::UpdateTabs(const std::string& id) {
  ForEachCurrentBrowserWindowInterfaceOrderedByActivation(
      [&](BrowserWindowInterface* window) {
        if (window->GetProfile() != &profile_.get()) {
          return true;
        }
        TabStripModel* tabs = window->GetTabStripModel();
        for (int i = 0; i < tabs->count(); ++i) {
          if (ContainerTabHelper* helper = ContainerTabHelper::FromWebContents(
                  tabs->GetWebContentsAt(i));
              helper && (id.empty() || helper->container_id() == id)) {
            helper->Update();
          }
        }
        return true;
      });
}

void ContainerService::RemovePendingDirectories() {
  PrefService* prefs = profile_->GetPrefs();
  const base::ListValue& pending =
      prefs->GetList(aws::kContainersPendingDeletePref);
  if (pending.empty()) {
    return;
  }
  // Only directories of this profile's container partitions:
  // <profile>/Storage/ext/bhahma-ct/...
  const base::FilePath root = profile_->GetPath()
                                  .Append(FILE_PATH_LITERAL("Storage"))
                                  .Append(FILE_PATH_LITERAL("ext"))
                                  .AppendASCII(kPartitionDomain);
  std::vector<base::FilePath> paths;
  for (const base::Value& value : pending) {
    if (const std::string* path = value.GetIfString()) {
      const base::FilePath dir = base::FilePath::FromUTF8Unsafe(*path);
      if (root.IsParent(dir) && !dir.ReferencesParent()) {
        paths.push_back(dir);
      }
    }
  }
  prefs->ClearPref(aws::kContainersPendingDeletePref);
  base::ThreadPool::PostTask(
      FROM_HERE,
      {base::MayBlock(), base::TaskPriority::BEST_EFFORT,
       base::TaskShutdownBehavior::BLOCK_SHUTDOWN},
      base::BindOnce(
          [](std::vector<base::FilePath> paths) {
            for (const base::FilePath& path : paths) {
              base::DeletePathRecursively(path);
            }
          },
          std::move(paths)));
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

bool ContainerServiceFactory::ServiceIsCreatedWithBrowserContext() const {
  return true;
}

std::unique_ptr<KeyedService>
ContainerServiceFactory::BuildServiceInstanceForBrowserContext(
    content::BrowserContext* context) const {
  return std::make_unique<ContainerService>(
      Profile::FromBrowserContext(context));
}

}  // namespace bhahma::containers
