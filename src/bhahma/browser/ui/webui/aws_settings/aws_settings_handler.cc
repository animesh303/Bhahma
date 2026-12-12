// Copyright 2026 The Bhahma Authors.

#include "bhahma/browser/ui/webui/aws_settings/aws_settings_handler.h"

#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "base/functional/bind.h"
#include "base/strings/stringprintf.h"
#include "bhahma/browser/aws/aws_mode.h"
#include "bhahma/browser/aws/aws_profile_service_factory.h"
#include "bhahma/browser/containers/console_signin.h"
#include "bhahma/browser/containers/container_identity.h"
#include "bhahma/browser/containers/container_service.h"
#include "bhahma/browser/containers/portal_signin.h"
#include "bhahma/browser/guardrails/console_guard.h"
#include "bhahma/browser/guardrails/env_rules.h"
#include "bhahma/components/aws/aws_profile.h"
#include "bhahma/components/aws/env_classifier.h"
#include "chrome/browser/profiles/profile.h"
#include "components/prefs/pref_service.h"
#include "components/tabs/public/tab_interface.h"
#include "content/public/browser/web_contents.h"

namespace bhahma {

namespace {

constexpr char kDefaultRegion[] = "us-east-1";

std::string Hex(SkColor color) {
  return base::StringPrintf("#%02x%02x%02x", SkColorGetR(color),
                            SkColorGetG(color), SkColorGetB(color));
}

}  // namespace

AwsSettingsHandler::AwsSettingsHandler(
    Profile* profile,
    content::WebContents* web_contents,
    mojo::PendingReceiver<aws_settings::mojom::PageHandler> receiver)
    : profile_(profile),
      web_contents_(web_contents),
      receiver_(this, std::move(receiver)) {}

AwsSettingsHandler::~AwsSettingsHandler() = default;

aws_settings::mojom::StatePtr AwsSettingsHandler::BuildState() {
  auto state = aws_settings::mojom::State::New();
  PrefService& prefs = *profile_->GetPrefs();
  state->aws_mode = aws::IsAwsModeEnabled(prefs);
  for (std::string_view color : containers::kBandColorNames) {
    state->colors.emplace_back(color);
  }
  for (const aws::EnvRule& rule : guardrails::GetEnvRules(prefs)) {
    state->rules.push_back(aws_settings::mojom::EnvRule::New(
        rule.pattern, std::string(aws::EnvName(rule.env)),
        guardrails::IsValidPattern(rule.pattern)));
  }
  state->diagnostics = guardrails::GetConsoleGuardDiagnostics(profile_);

  aws::AwsProfileService* profiles =
      aws::AwsProfileServiceFactory::GetForProfile(profile_);
  containers::ContainerService* service =
      containers::ContainerServiceFactory::GetForProfile(profile_);
  if (!profiles || !service) {
    return state;
  }
  state->config_path = profiles->config_path().AsUTF8Unsafe();
  // CLI profiles, then containers opened from the AWS access portal, which
  // have no CLI profile (CONT-R9).
  std::vector<aws::AwsProfile> listed = profiles->GetProfiles();
  for (const containers::Container& container : service->GetContainers()) {
    if (!profiles->FindProfile(container.profile)) {
      if (std::optional<aws::AwsProfile> portal =
              containers::PortalProfileFromName(container.profile)) {
        listed.push_back(std::move(*portal));
      }
    }
  }
  for (const aws::AwsProfile& profile : listed) {
    const bool from_portal = !profiles->FindProfile(profile.name);
    auto item = aws_settings::mojom::Profile::New();
    item->name = profile.name;
    item->account_id = profile.account_id;
    item->role = profile.role_name;
    item->region = profile.region;
    item->env = std::string(
        aws::EnvName(guardrails::ClassifyProfile(profile, prefs)));
    item->can_sign_in =
        !from_portal && profile.type != aws::AwsProfileType::kStaticKeys;
    std::optional<containers::Container> container =
        service->FindForProfile(profile.name);
    if (container) {
      item->container_id = container->id;
      item->color = container->color;
      item->container_name = container->name;
      item->account_name = container->account_name;
    }
    item->band = Hex(containers::BandColor(
        container && !container->color.empty() ? container->color
                                               : profile.color_hint,
        profile.account_id, profile.name));
    state->profiles.push_back(std::move(item));
  }
  for (const containers::Container& container : service->GetContainers()) {
    if (!profiles->FindProfile(container.profile) &&
        !containers::PortalProfileFromName(container.profile)) {
      state->orphans.push_back(
          aws_settings::mojom::Orphan::New(container.id, container.profile));
    }
  }
  return state;
}

void AwsSettingsHandler::Reply(GetStateCallback callback) {
  aws::AwsProfileService* profiles =
      aws::AwsProfileServiceFactory::GetForProfile(profile_);
  if (profiles && !profiles->loaded()) {
    // Observing loads the file; OnAwsProfilesChanged() answers.
    waiting_.push_back(std::move(callback));
    if (!observation_.IsObserving()) {
      observation_.Observe(profiles);
    }
    return;
  }
  std::move(callback).Run(BuildState());
}

void AwsSettingsHandler::OnAwsProfilesChanged() {
  std::vector<GetStateCallback> waiting = std::move(waiting_);
  for (GetStateCallback& callback : waiting) {
    std::move(callback).Run(BuildState());
  }
}

void AwsSettingsHandler::GetState(GetStateCallback callback) {
  // Re-read the profiles each time the page asks (CONT-R2 AC6), and answer
  // once that load is in.
  aws::AwsProfileService* profiles =
      aws::AwsProfileServiceFactory::GetForProfile(profile_);
  if (profiles && !profiles->config_path().empty()) {
    waiting_.push_back(std::move(callback));
    if (!observation_.IsObserving()) {
      observation_.Observe(profiles);
    }
    profiles->Reload();
    return;
  }
  Reply(std::move(callback));
}

void AwsSettingsHandler::SetColor(const std::string& container_id,
                                  const std::string& color,
                                  SetColorCallback callback) {
  if (containers::ContainerService* service =
          containers::ContainerServiceFactory::GetForProfile(profile_)) {
    service->SetColor(container_id, color);
  }
  Reply(std::move(callback));
}

void AwsSettingsHandler::SetName(const std::string& container_id,
                                 const std::string& name,
                                 SetNameCallback callback) {
  if (containers::ContainerService* service =
          containers::ContainerServiceFactory::GetForProfile(profile_)) {
    service->SetName(container_id, name);
  }
  Reply(std::move(callback));
}

void AwsSettingsHandler::ClearData(const std::string& container_id,
                                   ClearDataCallback callback) {
  containers::ContainerService* service =
      containers::ContainerServiceFactory::GetForProfile(profile_);
  if (!service) {
    Reply(std::move(callback));
    return;
  }
  service->ClearData(container_id,
                     base::BindOnce(&AwsSettingsHandler::Reply,
                                    weak_factory_.GetWeakPtr(),
                                    std::move(callback)));
}

void AwsSettingsHandler::DeleteContainer(const std::string& container_id,
                                         DeleteContainerCallback callback) {
  containers::ContainerService* service =
      containers::ContainerServiceFactory::GetForProfile(profile_);
  if (!service) {
    Reply(std::move(callback));
    return;
  }
  if (!service->Find(container_id)) {
    Reply(std::move(callback));
    return;
  }
  // The reply waits for the data to be cleared.
  service->Delete(container_id,
                  base::BindOnce(&AwsSettingsHandler::Reply,
                                 weak_factory_.GetWeakPtr(),
                                 std::move(callback)));
}

void AwsSettingsHandler::OpenTab(const std::string& profile,
                                 OpenTabCallback callback) {
  aws::AwsProfileService* profiles =
      aws::AwsProfileServiceFactory::GetForProfile(profile_);
  containers::ContainerService* service =
      containers::ContainerServiceFactory::GetForProfile(profile_);
  tabs::TabInterface* tab = tabs::TabInterface::MaybeGetFromContents(web_contents_);
  const aws::AwsProfile* found =
      profiles && profiles->loaded() ? profiles->FindProfile(profile) : nullptr;
  if (service && found && tab && tab->GetBrowserWindowInterface()) {
    const containers::Container container =
        service->EnsureForProfile(found->name);
    service->OpenTab(tab->GetBrowserWindowInterface(), container.id,
                     containers::ConsoleHomeUrl(found->region.empty()
                                                    ? kDefaultRegion
                                                    : found->region));
  }
  Reply(std::move(callback));
}

void AwsSettingsHandler::SignIn(const std::string& profile) {
  aws::AwsProfileService* profiles =
      aws::AwsProfileServiceFactory::GetForProfile(profile_);
  tabs::TabInterface* tab = tabs::TabInterface::MaybeGetFromContents(web_contents_);
  if (profiles && profiles->loaded() && profiles->FindProfile(profile) && tab &&
      tab->GetBrowserWindowInterface()) {
    containers::OpenConsoleFromUi(tab->GetBrowserWindowInterface(), profile);
  }
}

void AwsSettingsHandler::SetEnvRules(
    std::vector<aws_settings::mojom::EnvRulePtr> rules,
    SetEnvRulesCallback callback) {
  std::vector<aws::EnvRule> valid;
  for (const aws_settings::mojom::EnvRulePtr& rule : rules) {
    std::optional<aws::AwsEnv> env = aws::ParseEnvName(rule->env);
    if (env && !rule->pattern.empty() &&
        guardrails::IsValidPattern(rule->pattern)) {
      valid.push_back(aws::EnvRule{rule->pattern, *env});
    }
  }
  guardrails::SetEnvRules(*profile_->GetPrefs(), valid);
  if (containers::ContainerService* service =
          containers::ContainerServiceFactory::GetForProfile(profile_)) {
    service->RefreshTabs();
  }
  Reply(std::move(callback));
}

}  // namespace bhahma
