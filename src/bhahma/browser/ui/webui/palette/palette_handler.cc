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
#include "bhahma/browser/ui/webui/palette/palette_catalog.h"
#include "bhahma/components/palette/fuzzy_match.h"
#include "chrome/browser/bookmarks/bookmark_model_factory.h"
#include "chrome/browser/history/history_service_factory.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_commands.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface_iterator.h"
#include "chrome/browser/ui/chrome_pages.h"
#include "chrome/browser/ui/singleton_tabs.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/browser/ui/webui/top_chrome/top_chrome_web_ui_controller.h"
#include "chrome/browser/ui/webui/webui_embedding_context.h"
#include "components/bookmarks/browser/bookmark_model.h"
#include "components/bookmarks/browser/bookmark_node.h"
#include "components/history/core/browser/history_service.h"
#include "components/history/core/browser/history_types.h"
#include "components/tabs/public/tab_interface.h"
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
    LoadHistory();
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
  } else if (base::StartsWith(rest, kSettingPrefix)) {
    std::string_view sub_page = rest.substr(kSettingPrefix.size());
    for (const SettingEntry& setting : GetSettings()) {
      if (sub_page == setting.sub_page) {
        chrome::ShowSettingsSubPage(browser, sub_page);
        return;
      }
    }
  } else if (base::StartsWith(rest, kUrlPrefix)) {
    GURL url(rest.substr(kUrlPrefix.size()));
    // Bookmarks and history only hold web and file URLs, but check anyway:
    // the id comes from the page.
    if (url.is_valid() && (url.SchemeIsHTTPOrHTTPS() || url.SchemeIsFile())) {
      ShowSingletonTab(browser, url);
    }
  }
}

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
