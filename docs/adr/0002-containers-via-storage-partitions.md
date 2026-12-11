# ADR 0002: Containers through fixed storage partitions, with a profile fallback

- Status: Accepted; spike CONT-T1 passed on 2026-12-11 (fixed partitions, no fallback)
- Relates to: CONT-R3, CONT-R4, CONT-R8

## Context
AWS engineers need several AWS accounts signed in at once. The AWS console's own multi-session has an identity cap and isn't driven by CLI profiles. Chromium separates cookie jars per **profile** (one window per profile) and per **StoragePartition**, which guest views and isolated web apps use.

## Decision
- Implement container tabs as regular tabs whose SiteInstances use a fixed, persistent `StoragePartitionConfig("bhahma-ct", <container_id>)`.
- Popups and new tabs from a container tab inherit its partition through two hooks: noopener windows in `WebContentsImpl::CreateNewWindow` (patch 0005) and new tabs in `chrome::Navigate` / `CreateTargetContents` (patch 0006). Windows with an opener inherit it upstream already.
- The container ID is stored in session restore data.
- If the spike shows that fixed partitions cannot be kept across cross-site navigations or popups in regular tabs, fall back to **one hidden Chrome profile per container** (CONT-R8).

## Consequences
- **Partitions:** low memory overhead, and container tabs mix with normal tabs in one window. This relies on content-layer behaviour that is less exercised outside guests, so there is a risk of edge-case bugs.
- **Profiles (fallback):** robust and fully supported upstream, but each container gets its own window and profile services (more RAM), and extensions must be installed per profile.

## Spike result
Run on 2026-12-11 against 160.0.8195.19 (`bhahma_browsertests --gtest_filter=ContainerSpike* --run-manual --no-sandbox`, source: `src/bhahma/browser/aws/spike/`):

| Case | Upstream only | With patches 0005 + 0006 |
|---|---|---|
| AC1: cookie set in container A is absent in container B and in a normal tab | pass | pass |
| AC3: browser- and renderer-initiated cross-site navigations stay in the container; cookie still there on return | pass | pass |
| AC2: `window.open` with an opener | pass (same BrowsingInstance) | pass |
| AC2: `window.open(..., 'noopener')` / `target=_blank` | **fails**: new default-partition SiteInstance (`WebContentsImpl::CreateNewWindow`) | pass |
| AC2: middle-click on a link / "Open link in new tab" | **fails**: `CreateTargetContents` in `browser_navigator.cc` uses a default-profile SiteInstance | pass (negative check: disabling the hook makes it fail again) |
| Reload and back stay in the container (CONT-R4 groundwork) | pass | pass |

**Decision: go.** Containers use fixed storage partitions in regular tabs, with two small hook patches:
- `0005-content-container-noopener-popups.patch` (content, `web_contents_impl.cc`): noopener windows from a `bhahma-ct` partition get `SiteInstance::CreateForFixedStoragePartition` with the opener's config.
- `0006-navigator-container-new-tabs.patch` (chrome, `browser_navigator.cc`): new tabs without an opener inherit the source's `bhahma-ct` partition.

The CONT-R8 profile fallback is not needed. Session restore (CONT-R4) was not part of the spike. It needs the container ID in session data (planned patch for `SessionService`), which is Bhahma-owned state, not a content-layer limitation.

Follow-up: both patches compare against the literal `"bhahma-ct"`. When containers are built (CONT-T4), move the constant to a pure `//bhahma/components/aws` header that both hooks include.
