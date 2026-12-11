// Copyright 2026 The Bhahma Authors.

#include "bhahma/browser/autocomplete/aws_provider.h"

#include <string>

#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "bhahma/browser/autocomplete/aws_suggestions.h"
#include "components/omnibox/browser/autocomplete_input.h"
#include "components/omnibox/browser/autocomplete_match.h"
#include "components/omnibox/browser/autocomplete_provider_client.h"
#include "components/prefs/pref_service.h"

namespace bhahma::aws {
namespace {

// bhahma::aws::kAwsModeEnabledPref, spelled out to keep this target free of
// //bhahma/browser/aws (AwsModeOff tests check the two stay equal).
constexpr char kAwsModePref[] = "bhahma.aws.enabled";
constexpr char16_t kKeyword[] = u"aws ";

}  // namespace

AwsProvider::AwsProvider(AutocompleteProviderClient* client)
    : AutocompleteProvider(AutocompleteProvider::Type::kBhahmaAws),
      client_(client) {}

AwsProvider::~AwsProvider() = default;

bool AwsProvider::AwsModeEnabled() const {
  PrefService* prefs = client_->GetPrefs();
  return prefs && prefs->FindPreference(kAwsModePref) &&
         prefs->GetBoolean(kAwsModePref);
}

void AwsProvider::Start(const AutocompleteInput& input, bool minimal_changes) {
  matches_.clear();
  if (input.IsZeroSuggest() || !AwsModeEnabled()) {
    return;
  }
  const std::u16string& text = input.text();

  if (std::optional<ArnSuggestion> arn = SuggestForArn(text)) {
    AutocompleteMatch match(this, kArnRelevance, /*deletable=*/false,
                            omnibox::AutocompleteMatchType::kNavsuggest);
    match.destination_url = arn->url;
    match.fill_into_edit = base::UTF8ToUTF16(arn->url.spec());
    match.contents = arn->title;
    match.contents_class = {
        ACMatchClassification(0, ACMatchClassification::NONE)};
    match.description = base::UTF8ToUTF16(arn->url.host());
    match.description_class = {
        ACMatchClassification(0, ACMatchClassification::URL)};
    match.allowed_to_be_default_match = true;
    match.RecordAdditionalInfo("bhahma_aws_account", arn->account_id);
    matches_.push_back(std::move(match));
    return;
  }

  if (text.size() <= std::size(kKeyword) - 1 ||
      !base::StartsWith(text, kKeyword,
                        base::CompareCase::INSENSITIVE_ASCII)) {
    return;
  }
  const std::u16string query = text.substr(std::size(kKeyword) - 1);
  const std::string region = RegionFromConsoleUrl(input.current_url());
  int relevance = kKeywordTopRelevance;
  for (const ServiceSuggestion& service :
       SuggestServices(query, region, kMaxKeywordMatches)) {
    AutocompleteMatch match(this, relevance, /*deletable=*/false,
                            omnibox::AutocompleteMatchType::kNavsuggest);
    match.destination_url = service.url;
    match.fill_into_edit = base::UTF8ToUTF16(service.url.spec());
    match.contents = service.name + u" — AWS console";
    match.contents_class = {
        ACMatchClassification(0, ACMatchClassification::MATCH)};
    match.description = base::UTF8ToUTF16(
        region.empty() ? std::string("default region") : region);
    match.description_class = {
        ACMatchClassification(0, ACMatchClassification::DIM)};
    // Only the best one can take Enter.
    match.allowed_to_be_default_match = relevance == kKeywordTopRelevance;
    matches_.push_back(std::move(match));
    relevance -= 10;
  }
}

}  // namespace bhahma::aws
