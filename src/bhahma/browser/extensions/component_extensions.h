// Copyright 2026 The Bhahma Authors.
//
// Bhahma's component extensions: small MV3 extensions shipped in
// <exe dir>/resources/bhahma/<name>, each loaded only while its setting is on
// and unloaded when it is turned off. With a setting off, its script is not
// in the browser at all (PAL-R7, NAV-R9 AC1, CONT-R1).
//   arn_links   AWS mode && Linkify ARNs   (PAL-R7)
//   link_hints  Keyboard link hints        (NAV-R9)
//   console_guard  AWS mode && Console guardrails  (GUARD-R3)
// Hook patch 0016 allowlists their IDs.

#ifndef BHAHMA_BROWSER_EXTENSIONS_COMPONENT_EXTENSIONS_H_
#define BHAHMA_BROWSER_EXTENSIONS_COMPONENT_EXTENSIONS_H_

#include <map>
#include <optional>
#include <string>
#include <vector>

#include "base/files/file_path.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#include "base/no_destructor.h"
#include "base/values.h"
#include "chrome/browser/profiles/profile_keyed_service_factory.h"
#include "components/keyed_service/core/keyed_service.h"
#include "components/prefs/pref_change_registrar.h"

class Profile;
class PrefService;

namespace bhahma::extensions {

struct ComponentExtension {
  const char* id;
  const char* directory;  // Under <exe dir>/resources/bhahma.
  bool (*should_load)(const PrefService& prefs);
};

inline constexpr char kArnLinksExtensionId[] =
    "amnhancggmcdagfffdbhpaoojjilfjne";
inline constexpr char kLinkHintsExtensionId[] =
    "nilcamnabkmndacoboibjbmbamiafbkm";
// Also guardrails::kConsoleGuardExtensionId.
inline constexpr char kConsoleGuardExtensionId[] =
    "beckmnchmeakijobaheiepfhfknkjdpb";

const std::vector<ComponentExtension>& GetComponentExtensions();

// <exe dir>/resources/bhahma.
base::FilePath GetComponentExtensionsRoot();

class ComponentExtensionManager : public KeyedService {
 public:
  explicit ComponentExtensionManager(Profile* profile);
  ComponentExtensionManager(const ComponentExtensionManager&) = delete;
  ComponentExtensionManager& operator=(const ComponentExtensionManager&) =
      delete;
  ~ComponentExtensionManager() override;

  // Whether `id` is added to the component loader (it may still be loading).
  bool IsAdded(const std::string& id) const;

  // KeyedService:
  void Shutdown() override;

 private:
  void Update();
  void OnManifestRead(std::string id,
                      base::FilePath directory,
                      std::optional<base::DictValue> manifest);

  raw_ptr<Profile> profile_;
  PrefChangeRegistrar registrar_;
  // Extensions added, and those whose manifest is being read.
  std::map<std::string, bool> added_;
  std::map<std::string, bool> reading_;
  base::WeakPtrFactory<ComponentExtensionManager> weak_factory_{this};
};

class ComponentExtensionManagerFactory : public ProfileKeyedServiceFactory {
 public:
  static ComponentExtensionManager* GetForProfile(Profile* profile);
  static ComponentExtensionManagerFactory* GetInstance();

 private:
  friend base::NoDestructor<ComponentExtensionManagerFactory>;
  ComponentExtensionManagerFactory();
  ~ComponentExtensionManagerFactory() override;

  // BrowserContextKeyedServiceFactory:
  std::unique_ptr<KeyedService> BuildServiceInstanceForBrowserContext(
      content::BrowserContext* context) const override;
  bool ServiceIsCreatedWithBrowserContext() const override;
};

}  // namespace bhahma::extensions

#endif  // BHAHMA_BROWSER_EXTENSIONS_COMPONENT_EXTENSIONS_H_
