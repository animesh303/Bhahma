// Copyright 2026 The Bhahma Authors.

#include "bhahma/browser/ui/webui/palette/palette_handler.h"

#include <algorithm>
#include <optional>
#include <string_view>
#include <utility>

#include "base/containers/span.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "base/time/time.h"
#include "bhahma/browser/autocomplete/aws_suggestions.h"
#include "bhahma/browser/aws/aws_mode.h"
#include "bhahma/browser/aws/aws_profile_service.h"
#include "bhahma/browser/aws/aws_profile_service_factory.h"
#include "bhahma/browser/containers/console_signin.h"
#include "bhahma/browser/ui/webui/palette/palette_catalog.h"
#include "bhahma/components/aws/service_catalog.h"
#include "bhahma/components/palette/fuzzy_match.h"
#include "chrome/browser/bookmarks/bookmark_model_factory.h"
#include "chrome/browser/history/history_service_factory.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_commands.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface_iterator.h"
#include "chrome/browser/ui/chrome_pages.h"
#include "chrome/browser/ui/extensions/extensions_container.h"
#include "chrome/browser/ui/singleton_tabs.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/browser/ui/toolbar/toolbar_action_view_model.h"
#include "chrome/browser/ui/toolbar/toolbar_actions_model.h"
#include "chrome/browser/ui/webui/top_chrome/top_chrome_web_ui_controller.h"
#include "bhahma/components/url/bhahma_scheme.h"
#include "chrome/browser/ui/side_panel/side_panel_entry.h"
#include "chrome/browser/ui/side_panel/side_panel_registry.h"
#include "chrome/browser/ui/side_panel/side_panel_ui.h"
#include "chrome/browser/ui/webui/webui_embedding_context.h"
#include "components/bookmarks/browser/bookmark_model.h"
#include "components/bookmarks/browser/bookmark_node.h"
#include "components/history/core/browser/history_service.h"
#include "components/history/core/browser/history_types.h"
#include "components/tabs/public/tab_interface.h"
#include "content/public/browser/navigation_controller.h"
#include "content/public/browser/web_contents.h"
#include "content/public/browser/web_ui.h"
#include "ui/base/base_window.h"
#include "ui/base/models/tree_node_iterator.h"

namespace bhahma::palette {
namespace {

constexpr size_t kMaxResults = 50;
// History is loaded once per palette page and matched locally (NAV-R5 AC2).
constexpr int kMaxHistoryEntries = 10000;
constexpr base::TimeDelta kHistoryWindow = base::Days(90);

// Added to the fuzzy score so that, at similar match quality, open tabs come
// before commands, then bookmarks, settings and history.
int KindBonus(mojom::ResultKind kind) {
  switch (kind) {
    case mojom::ResultKind::kTab:
      return 40;
    case mojom::ResultKind::kCommand:
      return 30;
    case mojom::ResultKind::kBookmark:
      return 20;
    case mojom::ResultKind::kSetting:
      return 15;
    case mojom::ResultKind::kAws:
      return 35;
    case mojom::ResultKind::kExtension:
      return 25;
    case mojom::ResultKind::kHistory:
      return 0;
  }
  return 0;
}

// The id prefixes; the rest of the id identifies the item.
constexpr std::string_view kTabPrefix = "tab:";
constexpr std::string_view kCommandPrefix = "cmd:";
constexpr std::string_view kUrlPrefix = "url:";
constexpr std::string_view kSettingPrefix = "set:";
// An extension ID; activation checks it against the toolbar actions model.
constexpr std::string_view kExtensionPrefix = "ext:";
// PAL-R6. Activation re-derives the URL from these, never from the page.
constexpr std::string_view kAwsArnPrefix = "aws-arn:";
constexpr std::string_view kAwsServicePrefix = "aws-svc:";
constexpr std::string_view kAwsRegionPrefix = "aws-region:";
// CONT-R5: "Open console: <AWS profile>" (signs in, in its container).
constexpr std::string_view kAwsConsolePrefix = "aws-console:";
// PANEL-R1: opens (or closes) the AWS side panel.
constexpr std::string_view kAwsPanelId = "aws-panel";
// COMPAT-R6: bhahma://import.
constexpr std::string_view kImportId = "bhahma-import";
// An ARN is what the user pasted: it outranks everything.
constexpr int kArnScore = 100000;

struct Candidate {
  int score = 0;
  // Keeps the providers' own order (for example most recent first) between
  // equal scores.
  size_t order = 0;
  mojom::ResultPtr result;
};

// Matches the query against the title first (with highlight positions), then
// against the secondary text (a URL or keywords) at a small penalty.
std::optional<int> Match(std::u16string_view query,
                         std::u16string_view title,
                         std::u16string_view secondary,
                         std::vector<uint32_t>* positions) {
  positions->clear();
  if (query.empty()) {
    return 0;
  }
  std::optional<FuzzyMatchResult> on_title = FuzzyMatch(query, title);
  std::optional<FuzzyMatchResult> on_secondary =
      secondary.empty() ? std::nullopt : FuzzyMatch(query, secondary);
  if (on_title &&
      (!on_secondary || on_title->score >= on_secondary->score - 8)) {
    for (size_t p : on_title->positions) {
      positions->push_back(static_cast<uint32_t>(p));
    }
    return on_title->score;
  }
  if (on_secondary) {
    return on_secondary->score - 8;
  }
  return std::nullopt;
}

class Collector {
 public:
  explicit Collector(std::u16string_view query) : query_(query) {}

  // Returns whether the item matched and was added.
  bool Add(mojom::ResultKind kind,
           std::string id,
           std::u16string_view title,
           std::u16string_view subtitle,
           std::u16string_view secondary) {
    std::vector<uint32_t> positions;
    std::optional<int> score = Match(query_, title, secondary, &positions);
    if (!score) {
      return false;
    }
    auto result = mojom::Result::New();
    result->id = std::move(id);
    result->kind = kind;
    result->title = base::UTF16ToUTF8(title);
    result->subtitle = base::UTF16ToUTF8(subtitle);
    result->title_matches = std::move(positions);
    candidates_.push_back(
        {*score + KindBonus(kind), candidates_.size(), std::move(result)});
    return true;
  }

  // Adds an item with a score of its own (no fuzzy match).
  void AddScored(mojom::ResultKind kind,
                 std::string id,
                 std::u16string_view title,
                 std::u16string_view subtitle,
                 int score) {
    auto result = mojom::Result::New();
    result->id = std::move(id);
    result->kind = kind;
    result->title = base::UTF16ToUTF8(title);
    result->subtitle = base::UTF16ToUTF8(subtitle);
    candidates_.push_back({score, candidates_.size(), std::move(result)});
  }

  std::vector<mojom::ResultPtr> Take() && {
    std::stable_sort(candidates_.begin(), candidates_.end(),
                     [](const Candidate& a, const Candidate& b) {
                       return a.score > b.score;
                     });
    std::vector<mojom::ResultPtr> out;
    for (Candidate& c : candidates_) {
      if (out.size() == kMaxResults) {
        break;
      }
      out.push_back(std::move(c.result));
    }
    return out;
  }

 private:
  std::u16string_view query_;
  std::vector<Candidate> candidates_;
};

// PAL-R6, defined below.
void CollectAws(const std::u16string& query,
                BrowserWindowInterface* browser,
                Collector& collector);
void ActivateAws(std::string_view id, BrowserWindowInterface* browser);

std::u16string TabTitle(content::WebContents* contents) {
  std::u16string title = contents->GetTitle();
  return title.empty() ? base::UTF8ToUTF16(contents->GetVisibleURL().spec())
                       : title;
}

}  // namespace

PaletteHandler::PaletteHandler(
    TopChromeWebUIController* webui_controller,
    mojo::PendingReceiver<mojom::PageHandler> receiver)
    : webui_controller_(webui_controller),
      receiver_(this, std::move(receiver)) {}

PaletteHandler::~PaletteHandler() = default;

BrowserWindowInterface* PaletteHandler::GetBrowser() {
  return webui::GetBrowserWindowInterface(
      webui_controller_->web_ui()->GetWebContents());
}

void PaletteHandler::LoadHistory() {
  history_requested_ = true;
  BrowserWindowInterface* browser = GetBrowser();
  history::HistoryService* history =
      browser ? HistoryServiceFactory::GetForProfile(
                    browser->GetProfile(), ServiceAccessType::EXPLICIT_ACCESS)
              : nullptr;
  if (!history) {
    history_loaded_ = true;
    return;
  }
  history::QueryOptions options;
  options.max_count = kMaxHistoryEntries;
  options.begin_time = base::Time::Now() - kHistoryWindow;
  options.duplicate_policy = history::QueryOptions::REMOVE_ALL_DUPLICATES;
  history->QueryHistory(std::u16string(), options,
                        base::BindOnce(&PaletteHandler::OnHistoryLoaded,
                                       weak_factory_.GetWeakPtr()),
                        &history_tracker_);
}

void PaletteHandler::OnHistoryLoaded(history::QueryResults results) {
  history_loaded_ = true;
  history_.clear();
  history_.reserve(results.size());
  for (const history::URLResult& r : results) {
    history_.push_back({r.title(), r.url()});
  }
  if (pending_callback_) {
    std::move(pending_callback_).Run(Collect(pending_query_));
  }
}

void PaletteHandler::Query(const std::string& query, QueryCallback callback) {
  std::u16string q = base::UTF8ToUTF16(base::TrimWhitespaceASCII(
      query, base::TRIM_ALL));
  if (!history_requested_) {
    // The first query of each opening: refresh what may have changed while
    // the palette was closed. AWS profiles re-read the config file, and list
    // names from the CLI only if the credentials file changed (CONT-R2 AC6).
    LoadHistory();
    if (BrowserWindowInterface* browser = GetBrowser()) {
      if (aws::AwsProfileService* profiles =
              aws::AwsProfileServiceFactory::GetForProfile(
                  browser->GetProfile())) {
        profiles->Reload();
      }
    }
  }
  if (!history_loaded_ && !q.empty()) {
    // Answer once history is in, so the first results do not reshuffle. A
    // newer query replaces an older pending one.
    if (pending_callback_) {
      std::move(pending_callback_).Run({});
    }
    pending_query_ = std::move(q);
    pending_callback_ = std::move(callback);
    return;
  }
  std::move(callback).Run(Collect(q));
}

std::vector<mojom::ResultPtr> PaletteHandler::Collect(
    const std::u16string& query) {
  Collector collector(query);
  BrowserWindowInterface* browser = GetBrowser();
  if (!browser) {
    return {};
  }
  Profile* profile = browser->GetProfile();

  // Open tabs of this profile, most recently used first.
  struct TabRef {
    base::TimeTicks last_active;
    raw_ptr<tabs::TabInterface> tab;
  };
  std::vector<TabRef> tabs;
  ForEachCurrentBrowserWindowInterfaceOrderedByActivation(
      [&](BrowserWindowInterface* window) {
        if (window->GetProfile() == profile &&
            window->GetType() == BrowserWindowInterface::TYPE_NORMAL) {
          TabStripModel* model = window->GetTabStripModel();
          for (int i = 0; i < model->count(); ++i) {
            tabs::TabInterface* tab = model->GetTabAtIndex(i);
            tabs.push_back(
                {tab->GetContents()->GetLastActiveTimeTicks(), tab});
          }
        }
        return true;
      });
  std::stable_sort(tabs.begin(), tabs.end(),
                   [](const TabRef& a, const TabRef& b) {
                     return a.last_active > b.last_active;
                   });
  tabs::TabInterface* current = browser->GetActiveTabInterface();
  for (const TabRef& ref : tabs) {
    if (query.empty() && ref.tab == current) {
      continue;  // Switching to the current tab is not useful.
    }
    content::WebContents* contents = ref.tab->GetContents();
    std::u16string url = base::UTF8ToUTF16(contents->GetVisibleURL().spec());
    collector.Add(mojom::ResultKind::kTab,
                  base::StrCat({kTabPrefix, base::NumberToString(
                                                ref.tab->GetHandle().raw_value())}),
                  TabTitle(contents), url, url);
  }

  for (const CommandEntry& command : GetCommands()) {
    if (query.empty() && !command.common) {
      continue;
    }
    collector.Add(mojom::ResultKind::kCommand,
                  base::StrCat({kCommandPrefix,
                                base::NumberToString(command.command_id)}),
                  command.label, u"", command.keywords);
  }

  if (query.empty()) {
    return std::move(collector).Take();
  }

  // PAL-R6: AWS results, only while AWS mode is on.
  if (aws::IsAwsModeEnabled(*profile->GetPrefs())) {
    CollectAws(query, browser, collector);
  }

  // Installed extensions' actions (open the popup, or click the action).
  if (ToolbarActionsModel* actions = ToolbarActionsModel::Get(profile);
      actions && actions->actions_initialized()) {
    for (const ToolbarActionsModel::ActionId& action_id :
         actions->action_ids()) {
      const std::u16string name = actions->GetExtensionName(action_id);
      if (name.empty()) {
        continue;
      }
      collector.Add(mojom::ResultKind::kExtension,
                    base::StrCat({kExtensionPrefix, action_id}), name,
                    u"Extension", u"extension " + name);
    }
  }

  collector.Add(mojom::ResultKind::kSetting, std::string(kImportId),
                u"Import from Google Chrome", u"Bookmarks, history, search engines",
                u"import chrome bookmarks history passwords extensions");
  for (const SettingEntry& setting : GetSettings()) {
    collector.Add(mojom::ResultKind::kSetting,
                  base::StrCat({kSettingPrefix, setting.sub_page}),
                  setting.label, u"", setting.keywords);
  }

  if (bookmarks::BookmarkModel* model =
          BookmarkModelFactory::GetForBrowserContext(profile);
      model && model->loaded()) {
    ui::TreeNodeIterator<const bookmarks::BookmarkNode> it(model->root_node());
    while (it.has_next()) {
      const bookmarks::BookmarkNode* node = it.Next();
      if (!node->is_url()) {
        continue;
      }
      std::u16string url = base::UTF8ToUTF16(node->url().spec());
      collector.Add(mojom::ResultKind::kBookmark,
                    base::StrCat({kUrlPrefix, node->url().spec()}),
                    node->GetTitle(), url, url);
    }
  }

  for (const HistoryEntry& entry : history_) {
    std::u16string url = base::UTF8ToUTF16(entry.url.spec());
    collector.Add(mojom::ResultKind::kHistory,
                  base::StrCat({kUrlPrefix, entry.url.spec()}),
                  entry.title.empty() ? url : entry.title, url, url);
  }

  return std::move(collector).Take();
}

namespace {

void CollectAws(const std::u16string& query,
                BrowserWindowInterface* browser,
                Collector& collector) {
  if (std::optional<aws::ArnSuggestion> arn = aws::SuggestForArn(query)) {
    collector.AddScored(
        mojom::ResultKind::kAws,
        base::StrCat({kAwsArnPrefix,
                      base::TrimWhitespaceASCII(base::UTF16ToUTF8(query),
                                                base::TRIM_ALL)}),
        arn->title, base::UTF8ToUTF16(arn->url.host()), kArnScore);
    return;
  }
  // The AWS side panel, under its name and its tabs' names.
  if (SidePanelRegistry* registry = SidePanelRegistry::From(browser);
      registry && registry->GetEntryForKey(
                      SidePanelEntryKey(SidePanelEntryId::kBhahmaAws))) {
    collector.Add(mojom::ResultKind::kAws, std::string(kAwsPanelId),
                  u"AWS panel", u"Logs, CLI and Cost",
                  u"aws panel side panel logs tail cli cost");
  }
  content::WebContents* active = browser->GetTabStripModel()
                                     ->GetActiveWebContents();
  const GURL current = active ? active->GetVisibleURL() : GURL();
  const std::string region = aws::RegionFromConsoleUrl(current);
  const std::u16string where =
      base::UTF8ToUTF16(region.empty() ? "AWS console" : "AWS console, " + region);

  for (const aws::ServiceSuggestion& service :
       aws::SuggestServices(query, region, 8)) {
    const aws::AwsService* entry =
        aws::ServiceCatalog::Get().Find(service.service_id);
    std::u16string keywords = base::UTF8ToUTF16(service.service_id);
    if (entry) {
      for (const std::string& alias : entry->aliases) {
        keywords += u" " + base::UTF8ToUTF16(alias);
      }
    }
    collector.Add(mojom::ResultKind::kAws,
                  base::StrCat({kAwsServicePrefix, service.service_id}),
                  service.name, where, keywords);
  }

  // "Open console: <profile>" for every profile that can sign in (CONT-R5).
  // Listing a profile loads ~/.aws/config on first use; until it has loaded
  // there are none.
  if (aws::AwsProfileService* profiles =
          aws::AwsProfileServiceFactory::GetForProfile(browser->GetProfile())) {
    for (const aws::AwsProfile& profile : profiles->GetProfiles()) {
      if (profile.type == aws::AwsProfileType::kStaticKeys) {
        continue;
      }
      std::vector<std::string> details;
      for (const std::string* part :
           {&profile.account_id, &profile.role_name, &profile.region}) {
        if (!part->empty()) {
          details.push_back(*part);
        }
      }
      const std::u16string title =
          base::UTF8ToUTF16("Open console: " + profile.name);
      collector.Add(mojom::ResultKind::kAws,
                    base::StrCat({kAwsConsolePrefix, profile.name}), title,
                    base::UTF8ToUTF16(base::JoinString(details, " \u00b7 ")),
                    base::UTF8ToUTF16("aws console login sign in " +
                                      profile.name + " " +
                                      profile.account_id));
    }
  }

  // "Switch region to ..." on a console page.
  if (aws::IsConsoleUrl(current)) {
    for (const aws::AwsRegion& candidate : aws::GetAwsRegions()) {
      if (candidate.id == region) {
        continue;
      }
      const std::u16string title = base::UTF8ToUTF16(
          base::StrCat({"Switch region to ", candidate.id}));
      collector.Add(mojom::ResultKind::kAws,
                    base::StrCat({kAwsRegionPrefix, candidate.id}), title,
                    base::UTF8ToUTF16(candidate.name),
                    base::UTF8ToUTF16(candidate.name));
    }
  }
}

}  // namespace

void PaletteHandler::Activate(const std::string& id) {
  BrowserWindowInterface* browser = GetBrowser();
  // Close first, so focus is back in the window when the command runs.
  Close();
  if (!browser) {
    return;
  }
  std::string_view rest(id);
  if (base::StartsWith(rest, kTabPrefix)) {
    int handle = 0;
    if (!base::StringToInt(rest.substr(kTabPrefix.size()), &handle)) {
      return;
    }
    tabs::TabInterface* tab = tabs::TabHandle(handle).Get();
    if (!tab || !tab->GetBrowserWindowInterface() ||
        tab->GetBrowserWindowInterface()->GetProfile() !=
            browser->GetProfile()) {
      return;
    }
    BrowserWindowInterface* window = tab->GetBrowserWindowInterface();
    TabStripModel* model = window->GetTabStripModel();
    int index = model->GetIndexOfTab(tab);
    if (index != TabStripModel::kNoTab) {
      model->ActivateTabAt(index);
      window->GetWindow()->Activate();
    }
  } else if (base::StartsWith(rest, kCommandPrefix)) {
    int command_id = 0;
    if (!base::StringToInt(rest.substr(kCommandPrefix.size()), &command_id)) {
      return;
    }
    // Only ids from the catalog, never an arbitrary command from the page.
    for (const CommandEntry& command : GetCommands()) {
      if (command.command_id == command_id) {
        chrome::ExecuteCommand(browser, command_id);
        return;
      }
    }
  } else if (rest == kImportId) {
    ShowSingletonTab(browser, GURL(kImportURL));
  } else if (base::StartsWith(rest, kSettingPrefix)) {
    std::string_view sub_page = rest.substr(kSettingPrefix.size());
    for (const SettingEntry& setting : GetSettings()) {
      if (sub_page == setting.sub_page) {
        chrome::ShowSettingsSubPage(browser, sub_page);
        return;
      }
    }
  } else if (base::StartsWith(rest, kExtensionPrefix)) {
    const std::string action_id(rest.substr(kExtensionPrefix.size()));
    ToolbarActionsModel* actions =
        ToolbarActionsModel::Get(browser->GetProfile());
    if (!actions || !actions->action_ids().contains(action_id)) {
      return;
    }
    // Like choosing it in the Extensions menu: shows its popup, or runs
    // its action (and grants the tab access, as a click does).
    if (ExtensionsContainer* container = ExtensionsContainer::From(*browser)) {
      if (ToolbarActionViewModel* action =
              container->GetActionForId(action_id)) {
        action->ExecuteUserAction(
            ToolbarActionViewModel::InvocationSource::kMenuEntry);
      }
    }
  } else if (base::StartsWith(rest, kAwsArnPrefix) ||
             base::StartsWith(rest, kAwsServicePrefix) ||
             base::StartsWith(rest, kAwsRegionPrefix) ||
             base::StartsWith(rest, kAwsConsolePrefix) || rest == kAwsPanelId) {
    ActivateAws(rest, browser);
  } else if (base::StartsWith(rest, kUrlPrefix)) {
    GURL url(rest.substr(kUrlPrefix.size()));
    // Bookmarks and history only hold web and file URLs, but check anyway:
    // the id comes from the page.
    if (url.is_valid() && (url.SchemeIsHTTPOrHTTPS() || url.SchemeIsFile())) {
      ShowSingletonTab(browser, url);
    }
  }
}

namespace {

void ActivateAws(std::string_view id, BrowserWindowInterface* browser) {
  if (!aws::IsAwsModeEnabled(*browser->GetProfile()->GetPrefs())) {
    return;
  }
  content::WebContents* active =
      browser->GetTabStripModel()->GetActiveWebContents();
  const GURL current = active ? active->GetVisibleURL() : GURL();
  if (id == kAwsPanelId) {
    const SidePanelEntryKey key(SidePanelEntryId::kBhahmaAws);
    SidePanelRegistry* registry = SidePanelRegistry::From(browser);
    if (SidePanelUI* ui = SidePanelUI::From(browser);
        ui && registry && registry->GetEntryForKey(key)) {
      ui->Show(key, SidePanelOpenTrigger::kAppMenu);
    }
    return;
  }
  if (base::StartsWith(id, kAwsArnPrefix)) {
    if (std::optional<aws::ArnSuggestion> arn = aws::SuggestForArn(
            base::UTF8ToUTF16(id.substr(kAwsArnPrefix.size())))) {
      ShowSingletonTab(browser, arn->url);
    }
  } else if (base::StartsWith(id, kAwsServicePrefix)) {
    const aws::AwsService* service = aws::ServiceCatalog::Get().Find(
        id.substr(kAwsServicePrefix.size()));
    if (service) {
      ShowSingletonTab(browser,
                       GURL(aws::ServiceCatalog::ConsoleUrl(
                           *service, aws::RegionFromConsoleUrl(current))));
    }
  } else if (base::StartsWith(id, kAwsConsolePrefix)) {
    // Only a profile from the config, never an arbitrary name from the page.
    const std::string name(id.substr(kAwsConsolePrefix.size()));
    aws::AwsProfileService* profiles =
        aws::AwsProfileServiceFactory::GetForProfile(browser->GetProfile());
    if (profiles && profiles->FindProfile(name)) {
      containers::OpenConsoleFromUi(browser, name);
    }
  } else if (base::StartsWith(id, kAwsRegionPrefix)) {
    const GURL url =
        aws::WithConsoleRegion(current, id.substr(kAwsRegionPrefix.size()));
    if (active && url.is_valid()) {
      active->GetController().LoadURL(url, content::Referrer(),
                                      ui::PAGE_TRANSITION_LINK, std::string());
    }
  }
}

}  // namespace

void PaletteHandler::ShowUI() {
  if (auto embedder = webui_controller_->embedder()) {
    embedder->ShowUI();
  }
}

void PaletteHandler::Close() {
  // The bubble keeps this page for the next Ctrl+K; reload history then, in
  // the background (the old copy answers until the new one arrives).
  history_requested_ = false;
  history_tracker_.TryCancelAll();
  if (pending_callback_) {
    std::move(pending_callback_).Run({});
  }
  if (!history_loaded_) {
    // Cancelled before the first load finished: answer without history
    // rather than wait for a load that will not come.
    history_loaded_ = true;
  }
  if (auto embedder = webui_controller_->embedder()) {
    embedder->CloseUI();
  }
}

}  // namespace bhahma::palette
