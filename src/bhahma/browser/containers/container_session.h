// Copyright 2026 The Bhahma Authors.
//
// Container tabs across restarts and Ctrl+Shift+T (CONT-R4). Hook patch 0021
// records a container tab's id as session tab extra data under
// kSessionExtraDataKey (SessionServiceBase, when the tab is added and when the
// session file is rebuilt; BrowserLiveTabContext, for closed tabs), and
// creates a restored tab with that container's SiteInstance.
//
// A restored id whose container no longer exists, or while AWS mode is off,
// gives a normal tab.

#ifndef BHAHMA_BROWSER_CONTAINERS_CONTAINER_SESSION_H_
#define BHAHMA_BROWSER_CONTAINERS_CONTAINER_SESSION_H_

#include <map>
#include <optional>
#include <string>

#include "base/memory/scoped_refptr.h"

class GURL;
class Profile;

namespace content {
class SiteInstance;
class WebContents;
}  // namespace content

namespace bhahma::containers {

inline constexpr char kSessionExtraDataKey[] = "bhahma_container";

// The container id to save for `tab`, or nullopt for a normal tab.
std::optional<std::string> SessionContainerId(content::WebContents* tab);

// Adds `tab`'s container id to `extra_data` (closed-tab entries).
void PopulateSessionExtraData(content::WebContents* tab,
                              std::map<std::string, std::string>* extra_data);

// The SiteInstance a restored tab is created with: the container's, for an
// `extra_data` naming a container that still exists, else null (the default).
scoped_refptr<content::SiteInstance> SiteInstanceForRestoredTab(
    Profile* profile,
    const std::map<std::string, std::string>& extra_data,
    const GURL& url);

}  // namespace bhahma::containers

#endif  // BHAHMA_BROWSER_CONTAINERS_CONTAINER_SESSION_H_
