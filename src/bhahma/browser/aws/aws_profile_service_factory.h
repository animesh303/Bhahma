// Copyright 2026 The Bhahma Authors.

#ifndef BHAHMA_BROWSER_AWS_AWS_PROFILE_SERVICE_FACTORY_H_
#define BHAHMA_BROWSER_AWS_AWS_PROFILE_SERVICE_FACTORY_H_

#include "base/no_destructor.h"
#include "chrome/browser/profiles/profile_keyed_service_factory.h"

class Profile;

namespace bhahma::aws {

class AwsProfileService;

class AwsProfileServiceFactory : public ProfileKeyedServiceFactory {
 public:
  // Null while AWS mode is off (CONT-R1): nothing is created or read until
  // the user turns it on. Incognito shares the original profile's service.
  static AwsProfileService* GetForProfile(Profile* profile);
  // Whether the service exists, without creating it (for tests).
  static bool HasServiceForTesting(Profile* profile);
  static AwsProfileServiceFactory* GetInstance();

 private:
  friend base::NoDestructor<AwsProfileServiceFactory>;

  AwsProfileServiceFactory();
  ~AwsProfileServiceFactory() override;

  // BrowserContextKeyedServiceFactory:
  std::unique_ptr<KeyedService> BuildServiceInstanceForBrowserContext(
      content::BrowserContext* context) const override;
};

}  // namespace bhahma::aws

#endif  // BHAHMA_BROWSER_AWS_AWS_PROFILE_SERVICE_FACTORY_H_
