// Copyright 2026 The Bhahma Authors.

#include "bhahma/browser/aws/aws_profile_service_factory.h"

#include "bhahma/browser/aws/aws_mode.h"
#include "bhahma/browser/aws/aws_profile_service.h"
#include "chrome/browser/profiles/profile.h"
#include "components/prefs/pref_service.h"

namespace bhahma::aws {

// static
AwsProfileService* AwsProfileServiceFactory::GetForProfile(Profile* profile) {
  if (!profile || !IsAwsModeEnabled(*profile->GetPrefs())) {
    return nullptr;
  }
  return static_cast<AwsProfileService*>(
      GetInstance()->GetServiceForBrowserContext(profile, /*create=*/true));
}

// static
bool AwsProfileServiceFactory::HasServiceForTesting(Profile* profile) {
  return GetInstance()->GetServiceForBrowserContext(profile,
                                                    /*create=*/false);
}

// static
AwsProfileServiceFactory* AwsProfileServiceFactory::GetInstance() {
  static base::NoDestructor<AwsProfileServiceFactory> instance;
  return instance.get();
}

AwsProfileServiceFactory::AwsProfileServiceFactory()
    : ProfileKeyedServiceFactory(
          "BhahmaAwsProfileService",
          ProfileSelections::Builder()
              .WithRegular(ProfileSelection::kRedirectedToOriginal)
              .WithGuest(ProfileSelection::kNone)
              .WithSystem(ProfileSelection::kNone)
              .WithAshInternals(ProfileSelection::kNone)
              .Build()) {}

AwsProfileServiceFactory::~AwsProfileServiceFactory() = default;

std::unique_ptr<KeyedService>
AwsProfileServiceFactory::BuildServiceInstanceForBrowserContext(
    content::BrowserContext* context) const {
  return std::make_unique<AwsProfileService>(
      AwsProfileService::DefaultConfigPath(),
      AwsProfileService::DefaultCredentialsPath());
}

}  // namespace bhahma::aws
