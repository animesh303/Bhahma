// Copyright 2026 The Bhahma Authors.
//
// The omnibox's AWS provider (PAL-R4, PAL-R5). WHERE AWS mode is on:
//   - an ARN typed or pasted becomes the default match "Open in AWS console";
//   - "aws <query>" suggests console services, in the region of the console
//     page the user is on.
// While AWS mode is off, Start() returns at once with no matches and no work,
// so turning AWS mode on needs no restart (CONT-R1).
//
// Created by ChromeAutocompleteProviderClient through hook patch 0015.

#ifndef BHAHMA_BROWSER_AUTOCOMPLETE_AWS_PROVIDER_H_
#define BHAHMA_BROWSER_AUTOCOMPLETE_AWS_PROVIDER_H_

#include "base/memory/raw_ptr.h"
#include "components/omnibox/browser/autocomplete_provider.h"

class AutocompleteProviderClient;

namespace bhahma::aws {

class AwsProvider : public AutocompleteProvider {
 public:
  // Relevances: above what-you-typed (1300 for a URL, ~1300 for a search),
  // so an ARN or "aws lam" opens the console on Enter.
  static constexpr int kArnRelevance = 1500;
  static constexpr int kKeywordTopRelevance = 1450;
  static constexpr size_t kMaxKeywordMatches = 5;

  explicit AwsProvider(AutocompleteProviderClient* client);
  AwsProvider(const AwsProvider&) = delete;
  AwsProvider& operator=(const AwsProvider&) = delete;

  // AutocompleteProvider:
  void Start(const AutocompleteInput& input, bool minimal_changes) override;

 private:
  ~AwsProvider() override;

  bool AwsModeEnabled() const;

  raw_ptr<AutocompleteProviderClient> client_;
};

}  // namespace bhahma::aws

#endif  // BHAHMA_BROWSER_AUTOCOMPLETE_AWS_PROVIDER_H_
