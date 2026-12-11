// Copyright 2026 The Bhahma Authors.
//
// CONT-T1 spike: can a regular browser tab keep a fixed StoragePartition the
// way CONT-R3 needs? Each test asserts one CONT-R3 acceptance criterion
// against upstream Chromium behaviour, with no Bhahma patches to content or
// chrome. Failures here are spike findings, not regressions.
//
// The tests are MANUAL_ so the normal bhahma_browsertests run skips them. Run:
//   bhahma_browsertests --gtest_filter=ContainerSpike* --run-manual
//                       --no-sandbox --test-launcher-jobs=1

#include <memory>
#include <string>

#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/test/base/in_process_browser_test.h"
#include "content/public/browser/browser_context.h"
#include "content/public/browser/navigation_controller.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/site_instance.h"
#include "content/public/browser/storage_partition.h"
#include "content/public/browser/storage_partition_config.h"
#include "content/public/browser/web_contents.h"
#include "content/public/test/browser_test.h"
#include "content/public/test/browser_test_utils.h"
#include "content/public/test/hit_test_region_observer.h"
#include "net/dns/mock_host_resolver.h"
#include "net/test/embedded_test_server/embedded_test_server.h"
#include "testing/gtest/include/gtest/gtest.h"
#include "third_party/blink/public/common/input/web_mouse_event.h"

namespace bhahma::aws {
namespace {

constexpr char kPartitionDomain[] = "bhahma-ct";

class ContainerSpikeBrowserTest : public InProcessBrowserTest {
 protected:
  void SetUpOnMainThread() override {
    InProcessBrowserTest::SetUpOnMainThread();
    host_resolver()->AddRule("*", "127.0.0.1");
    ASSERT_TRUE(embedded_test_server()->Start());
  }

  Profile* profile() { return browser()->GetProfile(); }
  TabStripModel* tabs() { return browser()->GetTabStripModel(); }

  content::StoragePartitionConfig ContainerConfig(const std::string& id) {
    return content::StoragePartitionConfig::Create(profile(), kPartitionDomain,
                                                   id, /*in_memory=*/false);
  }

  content::StoragePartition* ContainerPartition(const std::string& id) {
    return profile()->GetStoragePartition(ContainerConfig(id));
  }

  GURL Url(const std::string& host) {
    return embedded_test_server()->GetURL(host, "/title1.html");
  }

  // Opens a foreground tab whose SiteInstance is fixed to container `id`.
  content::WebContents* OpenContainerTab(const std::string& id,
                                         const GURL& url) {
    scoped_refptr<content::SiteInstance> site_instance =
        content::SiteInstance::CreateForFixedStoragePartition(
            profile(), url, ContainerConfig(id));
    content::WebContents::CreateParams params(profile(), site_instance);
    std::unique_ptr<content::WebContents> contents =
        content::WebContents::Create(params);
    content::WebContents* raw = contents.get();
    tabs()->AppendWebContents(std::move(contents), /*foreground=*/true);
    EXPECT_TRUE(content::NavigateToURL(raw, url));
    return raw;
  }

  static content::StoragePartition* PartitionOf(content::WebContents* wc) {
    return wc->GetPrimaryMainFrame()->GetStoragePartition();
  }

  static std::string Cookies(content::WebContents* wc) {
    return content::EvalJs(wc, "document.cookie").ExtractString();
  }
};

// AC1: a cookie set in container A is not visible in container B or in a
// normal tab on the same site.
IN_PROC_BROWSER_TEST_F(ContainerSpikeBrowserTest, MANUAL_Ac1CookieIsolation) {
  content::WebContents* a = OpenContainerTab("A", Url("a.test"));
  ASSERT_EQ(PartitionOf(a), ContainerPartition("A"));
  ASSERT_TRUE(content::ExecJs(a, "document.cookie = 'who=containerA'"));
  EXPECT_EQ(Cookies(a), "who=containerA");

  content::WebContents* b = OpenContainerTab("B", Url("a.test"));
  EXPECT_EQ(PartitionOf(b), ContainerPartition("B"));
  EXPECT_EQ(Cookies(b), "");

  content::WebContents* normal = tabs()->GetWebContentsAt(0);
  ASSERT_TRUE(content::NavigateToURL(normal, Url("a.test")));
  EXPECT_EQ(PartitionOf(normal), profile()->GetDefaultStoragePartition());
  EXPECT_EQ(Cookies(normal), "");
}

// AC3: cross-site navigations inside a container tab stay in the container.
IN_PROC_BROWSER_TEST_F(ContainerSpikeBrowserTest, MANUAL_Ac3CrossSiteStays) {
  content::WebContents* a = OpenContainerTab("A", Url("a.test"));
  ASSERT_TRUE(content::ExecJs(a, "document.cookie = 'who=containerA'"));

  // Browser-initiated cross-site navigation (typed URL).
  ASSERT_TRUE(content::NavigateToURL(a, Url("b.test")));
  EXPECT_EQ(PartitionOf(a), ContainerPartition("A"));

  // Renderer-initiated cross-site navigation (link click / location change).
  ASSERT_TRUE(content::NavigateToURLFromRenderer(a, Url("c.test")));
  EXPECT_EQ(PartitionOf(a), ContainerPartition("A"));

  // Back to the first site: the container's cookie is still there.
  ASSERT_TRUE(content::NavigateToURL(a, Url("a.test")));
  EXPECT_EQ(PartitionOf(a), ContainerPartition("A"));
  EXPECT_EQ(Cookies(a), "who=containerA");
}

// AC2 (a): window.open with an opener.
IN_PROC_BROWSER_TEST_F(ContainerSpikeBrowserTest, MANUAL_Ac2WindowOpen) {
  content::WebContents* a = OpenContainerTab("A", Url("a.test"));
  content::WebContentsAddedObserver added;
  ASSERT_TRUE(content::ExecJs(
      a, content::JsReplace("window.open($1)", Url("b.test"))));
  content::WebContents* popup = added.GetWebContents();
  ASSERT_TRUE(content::WaitForLoadStop(popup));
  EXPECT_EQ(PartitionOf(popup), ContainerPartition("A"));
}

// AC2 (b): window.open with noopener (also what target=_blank links do by
// default).
IN_PROC_BROWSER_TEST_F(ContainerSpikeBrowserTest,
                       MANUAL_Ac2WindowOpenNoopener) {
  content::WebContents* a = OpenContainerTab("A", Url("a.test"));
  content::WebContentsAddedObserver added;
  ASSERT_TRUE(content::ExecJs(
      a, content::JsReplace("window.open($1, '_blank', 'noopener')",
                            Url("b.test"))));
  content::WebContents* popup = added.GetWebContents();
  ASSERT_TRUE(content::WaitForLoadStop(popup));
  EXPECT_EQ(PartitionOf(popup), ContainerPartition("A"));
}

// AC2 (c): middle-click on a link. The browser opens it in a new background
// tab through WebContentsDelegate::OpenURLFromTab, the same path as the
// context menu's "Open link in new tab".
IN_PROC_BROWSER_TEST_F(ContainerSpikeBrowserTest, MANUAL_Ac2MiddleClickLink) {
  content::WebContents* a = OpenContainerTab("A", Url("a.test"));
  ASSERT_TRUE(content::ExecJs(
      a, content::JsReplace(
             "const l = document.createElement('a');"
             "l.href = $1; l.textContent = 'link';"
             "l.style = 'position:fixed;inset:0;display:block';"
             "document.body.appendChild(l);",
             Url("b.test"))));
  content::WaitForHitTestData(a->GetPrimaryMainFrame());
  content::WebContentsAddedObserver added;
  content::SimulateMouseClick(a, 0, blink::WebMouseEvent::Button::kMiddle);
  content::WebContents* opened = added.GetWebContents();
  ASSERT_TRUE(content::WaitForLoadStop(opened));
  EXPECT_EQ(PartitionOf(opened), ContainerPartition("A"));
}

// Reload and history navigation keep the partition (needed for CONT-R4).
IN_PROC_BROWSER_TEST_F(ContainerSpikeBrowserTest, MANUAL_ReloadAndBackStay) {
  content::WebContents* a = OpenContainerTab("A", Url("a.test"));
  ASSERT_TRUE(content::NavigateToURL(a, Url("b.test")));
  a->GetController().Reload(content::ReloadType::NORMAL, false);
  ASSERT_TRUE(content::WaitForLoadStop(a));
  EXPECT_EQ(PartitionOf(a), ContainerPartition("A"));
  a->GetController().GoBack();
  ASSERT_TRUE(content::WaitForLoadStop(a));
  EXPECT_EQ(PartitionOf(a), ContainerPartition("A"));
}

}  // namespace
}  // namespace bhahma::aws
