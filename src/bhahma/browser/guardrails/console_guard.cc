// Copyright 2026 The Bhahma Authors.

#include "bhahma/browser/guardrails/console_guard.h"

#include <map>
#include <utility>

#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "bhahma/components/aws/aws_profile.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface_iterator.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "components/sessions/content/session_tab_helper.h"
#include "content/public/browser/web_contents.h"
#include "content/public/browser/web_contents_user_data.h"
#include "extensions/browser/api/storage/session_storage_manager.h"

namespace bhahma::guardrails {
namespace {

using ::extensions::SessionStorageManager;

class TabGuardContext : public content::WebContentsUserData<TabGuardContext> {
 public:
  TabGuardContext(content::WebContents* contents, ConsoleGuardContext context)
      : content::WebContentsUserData<TabGuardContext>(*contents),
        context_(std::move(context)) {}

  const ConsoleGuardContext& context() const { return context_; }
  void set_context(ConsoleGuardContext context) {
    context_ = std::move(context);
  }

 private:
  friend class content::WebContentsUserData<TabGuardContext>;
  ConsoleGuardContext context_;
  WEB_CONTENTS_USER_DATA_KEY_DECL();
};

WEB_CONTENTS_USER_DATA_KEY_IMPL(TabGuardContext);

// The tab ID the extension sees as sender.tab.id.
std::string StorageKey(content::WebContents* web_contents) {
  return base::StrCat(
      {"tab:", base::NumberToString(
                   sessions::SessionTabHelper::IdForTab(web_contents).id())});
}

void Publish(content::WebContents* web_contents,
             const ConsoleGuardContext* context) {
  if (!sessions::SessionTabHelper::IdForTab(web_contents).is_valid()) {
    return;
  }
  SessionStorageManager* storage =
      SessionStorageManager::GetForBrowserContext(
          web_contents->GetBrowserContext());
  if (!storage) {
    return;
  }
  std::vector<SessionStorageManager::ValueChange> changes;
  if (!context) {
    storage->Remove(kConsoleGuardExtensionId, StorageKey(web_contents),
                    changes);
    return;
  }
  std::map<std::string, base::Value> values;
  values.emplace(StorageKey(web_contents), base::Value(context->ToValue()));
  std::string error;
  storage->Set(kConsoleGuardExtensionId, std::move(values), changes, &error);
}

}  // namespace

std::string ConsoleGuardContext::ConfirmPhrase() const {
  return account_alias.empty() ? profile : account_alias;
}

base::DictValue ConsoleGuardContext::ToValue() const {
  base::DictValue value;
  value.Set("env", env);
  value.Set("profile", profile);
  value.Set("accountId", account_id);
  value.Set("accountAlias", account_alias);
  value.Set("region", region);
  value.Set("phrase", ConfirmPhrase());
  return value;
}

ConsoleGuardContext ContextForAwsProfile(const aws::AwsProfile& profile,
                                         std::string env,
                                         std::string account_alias) {
  ConsoleGuardContext context;
  context.env = std::move(env);
  context.profile = profile.name;
  context.account_id = profile.account_id;
  context.account_alias = std::move(account_alias);
  context.region = profile.region;
  return context;
}

void SetConsoleGuardContext(content::WebContents* web_contents,
                            std::optional<ConsoleGuardContext> context) {
  if (!context) {
    web_contents->RemoveUserData(TabGuardContext::UserDataKey());
    Publish(web_contents, nullptr);
    return;
  }
  if (TabGuardContext* data = TabGuardContext::FromWebContents(web_contents)) {
    data->set_context(std::move(*context));
  } else {
    TabGuardContext::CreateForWebContents(web_contents, std::move(*context));
  }
  Publish(web_contents,
          &TabGuardContext::FromWebContents(web_contents)->context());
}

const ConsoleGuardContext* GetConsoleGuardContext(
    content::WebContents* web_contents) {
  TabGuardContext* data = TabGuardContext::FromWebContents(web_contents);
  return data ? &data->context() : nullptr;
}

void PublishAllConsoleGuardContexts(Profile* profile) {
  ForEachCurrentBrowserWindowInterfaceOrderedByActivation(
      [&](BrowserWindowInterface* window) {
        if (window->GetProfile() != profile) {
          return true;
        }
        TabStripModel* model = window->GetTabStripModel();
        for (int i = 0; model && i < model->count(); ++i) {
          content::WebContents* contents = model->GetWebContentsAt(i);
          if (const ConsoleGuardContext* context =
                  GetConsoleGuardContext(contents)) {
            Publish(contents, context);
          }
        }
        return true;
      });
}

std::vector<std::string> GetConsoleGuardDiagnostics(
    content::BrowserContext* context) {
  std::vector<std::string> out;
  SessionStorageManager* storage =
      SessionStorageManager::GetForBrowserContext(context);
  const base::Value* list =
      storage ? storage->Get(kConsoleGuardExtensionId, "diagnostics")
              : nullptr;
  if (list && list->is_list()) {
    for (const base::Value& item : list->GetList()) {
      if (item.is_string()) {
        out.push_back(item.GetString());
      }
    }
  }
  return out;
}

}  // namespace bhahma::guardrails
