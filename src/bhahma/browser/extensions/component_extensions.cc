// Copyright 2026 The Bhahma Authors.

#include "bhahma/browser/extensions/component_extensions.h"

#include <utility>

#include "base/functional/bind.h"
#include "base/logging.h"
#include "base/path_service.h"
#include "base/task/thread_pool.h"
#include "bhahma/browser/aws/aws_mode.h"
#include "bhahma/browser/guardrails/console_guard.h"
#include "bhahma/browser/nav/nav_prefs.h"
#include "chrome/browser/extensions/component_loader.h"
#include "chrome/browser/extensions/component_loader_factory.h"
#include "chrome/browser/profiles/profile.h"
#include "components/prefs/pref_service.h"
#include "extensions/common/file_util.h"

namespace bhahma::extensions {
namespace {

bool ArnLinksOn(const PrefService& prefs) {
  return aws::IsAwsModeEnabled(prefs) &&
         prefs.GetBoolean(aws::kLinkifyArnsPref);
}

bool ConsoleGuardOn(const PrefService& prefs) {
  return aws::IsAwsModeEnabled(prefs) &&
         prefs.GetBoolean(aws::kConsoleGuardrailsPref);
}

bool LinkHintsOn(const PrefService& prefs) {
  return prefs.GetBoolean(nav::kLinkHintsPref);
}

std::optional<base::DictValue> ReadManifest(const base::FilePath& directory) {
  std::string error;
  std::optional<base::DictValue> manifest =
      ::extensions::file_util::LoadManifest(directory, &error);
  if (!manifest) {
    LOG(ERROR) << "Bhahma: cannot load component extension "
               << directory.BaseName() << ": " << error;
  }
  return manifest;
}

}  // namespace

const std::vector<ComponentExtension>& GetComponentExtensions() {
  static const base::NoDestructor<std::vector<ComponentExtension>> extensions({
      {kArnLinksExtensionId, "arn_links", &ArnLinksOn},
      {kLinkHintsExtensionId, "link_hints", &LinkHintsOn},
      {kConsoleGuardExtensionId, "console_guard", &ConsoleGuardOn},
  });
  return *extensions;
}

base::FilePath GetComponentExtensionsRoot() {
  base::FilePath exe_dir;
  base::PathService::Get(base::DIR_MODULE, &exe_dir);
  return exe_dir.AppendASCII("resources").AppendASCII("bhahma");
}

ComponentExtensionManager::ComponentExtensionManager(Profile* profile)
    : profile_(profile) {
  registrar_.Init(profile->GetPrefs());
  for (const char* pref : {aws::kAwsModeEnabledPref, aws::kLinkifyArnsPref,
                           aws::kConsoleGuardrailsPref, nav::kLinkHintsPref}) {
    registrar_.Add(pref,
                   base::BindRepeating(&ComponentExtensionManager::Update,
                                       base::Unretained(this)));
  }
  Update();
}

ComponentExtensionManager::~ComponentExtensionManager() = default;

void ComponentExtensionManager::Shutdown() {
  registrar_.RemoveAll();
  weak_factory_.InvalidateWeakPtrs();
}

bool ComponentExtensionManager::IsAdded(const std::string& id) const {
  return added_.contains(id);
}

void ComponentExtensionManager::Update() {
  ::extensions::ComponentLoader* loader =
      ::extensions::ComponentLoader::Get(profile_);
  if (!loader) {
    return;
  }
  const base::FilePath root = GetComponentExtensionsRoot();
  for (const ComponentExtension& extension : GetComponentExtensions()) {
    const bool want = extension.should_load(*profile_->GetPrefs());
    const std::string id = extension.id;
    if (want && !added_.contains(id) && !reading_.contains(id)) {
      reading_[id] = true;
      const base::FilePath directory = root.AppendASCII(extension.directory);
      base::ThreadPool::PostTaskAndReplyWithResult(
          FROM_HERE, {base::MayBlock(), base::TaskPriority::USER_VISIBLE},
          base::BindOnce(&ReadManifest, directory),
          base::BindOnce(&ComponentExtensionManager::OnManifestRead,
                         weak_factory_.GetWeakPtr(), id, directory));
    } else if (!want && added_.contains(id)) {
      loader->Remove(id);
      added_.erase(id);
    }
  }
}

void ComponentExtensionManager::OnManifestRead(
    std::string id,
    base::FilePath directory,
    std::optional<base::DictValue> manifest) {
  reading_.erase(id);
  ::extensions::ComponentLoader* loader =
      ::extensions::ComponentLoader::Get(profile_);
  if (!manifest || !loader) {
    return;
  }
  // The setting may have changed while the manifest was read.
  for (const ComponentExtension& extension : GetComponentExtensions()) {
    if (id == extension.id && !extension.should_load(*profile_->GetPrefs())) {
      return;
    }
  }
  const std::string added = loader->Add(std::move(*manifest), directory);
  if (added != id) {
    LOG(ERROR) << "Bhahma: component extension " << directory.BaseName()
               << " has ID " << added << ", expected " << id;
    if (!added.empty()) {
      loader->Remove(added);
    }
    return;
  }
  added_[id] = true;
  if (id == kConsoleGuardExtensionId) {
    // Its session storage was emptied when it last unloaded (GUARD-T3).
    guardrails::PublishAllConsoleGuardContexts(profile_);
  }
}

// static
ComponentExtensionManager* ComponentExtensionManagerFactory::GetForProfile(
    Profile* profile) {
  return static_cast<ComponentExtensionManager*>(
      GetInstance()->GetServiceForBrowserContext(profile, /*create=*/true));
}

// static
ComponentExtensionManagerFactory*
ComponentExtensionManagerFactory::GetInstance() {
  static base::NoDestructor<ComponentExtensionManagerFactory> instance;
  return instance.get();
}

ComponentExtensionManagerFactory::ComponentExtensionManagerFactory()
    : ProfileKeyedServiceFactory(
          "BhahmaComponentExtensionManager",
          ProfileSelections::Builder()
              .WithRegular(ProfileSelection::kOriginalOnly)
              .WithGuest(ProfileSelection::kNone)
              .WithSystem(ProfileSelection::kNone)
              .WithAshInternals(ProfileSelection::kNone)
              .Build()) {
  DependsOn(::extensions::ComponentLoaderFactory::GetInstance());
}

ComponentExtensionManagerFactory::~ComponentExtensionManagerFactory() = default;

std::unique_ptr<KeyedService>
ComponentExtensionManagerFactory::BuildServiceInstanceForBrowserContext(
    content::BrowserContext* context) const {
  return std::make_unique<ComponentExtensionManager>(
      Profile::FromBrowserContext(context));
}

bool ComponentExtensionManagerFactory::ServiceIsCreatedWithBrowserContext()
    const {
  return true;
}

}  // namespace bhahma::extensions
