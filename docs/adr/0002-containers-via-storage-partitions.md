# ADR 0002: Containers through fixed storage partitions, with a profile fallback

- Status: Accepted, pending spike CONT-T1
- Relates to: CONT-R3, CONT-R4, CONT-R8

## Context
AWS engineers need several AWS accounts signed in at once. The AWS console's own multi-session has an identity cap and isn't driven by CLI profiles. Chromium separates cookie jars per **profile** (one window per profile) and per **StoragePartition**, which guest views and isolated web apps use.

## Decision
- Implement container tabs as regular tabs whose SiteInstances use a fixed, persistent `StoragePartitionConfig("bhahma-ct", <container_id>)`.
- Popups and new tabs from a container tab inherit its partition through a hook in `chrome::Navigate`.
- The container ID is stored in session restore data.
- If the spike shows that fixed partitions cannot be kept across cross-site navigations or popups in regular tabs, fall back to **one hidden Chrome profile per container** (CONT-R8).

## Consequences
- **Partitions:** low memory overhead, and container tabs mix with normal tabs in one window. This relies on content-layer behaviour that is less exercised outside guests, so there is a risk of edge-case bugs.
- **Profiles (fallback):** robust and fully supported upstream, but each container gets its own window and profile services (more RAM), and extensions must be installed per profile.

## Spike result
_(filled in by CONT-T1)_
