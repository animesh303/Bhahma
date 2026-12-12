# 02 Lean defaults: tasks

### LEAN-T1 Audit pref and feature names against the pinned tag
Fill the mapping table in design.md with the exact identifiers and their file locations.
- Satisfies: LEAN-R1, LEAN-R2, LEAN-R3, LEAN-R4, LEAN-R5, LEAN-R6, LEAN-R7
- Proof: The table has no "candidate" entries left. Each has a source path.

### LEAN-T2 Write lean_catalog.cc and the pref-override hook
Add `0002-prefs-bhahma-defaults.patch`.
- Satisfies: LEAN-R1, LEAN-R3, LEAN-R4, LEAN-R6, LEAN-R7
- Proof: `bhahma_browsertests --gtest_filter=LeanPrefs*` passes.

### LEAN-T3 Add the feature-override hook
Add `0003-features-bhahma-overrides.patch`.
- Satisfies: LEAN-R2, LEAN-R5
- Proof: `LeanFeatures*` browser tests assert each feature's state.

### LEAN-T4 Add an assertion test for the features that stay on
- Satisfies: LEAN-R8
- Proof: `LeanKeepOn*` browser test.

### LEAN-T5 Disable the variations seed fetch and suppress consent prompts
- Satisfies: LEAN-R7, LEAN-R11
- Proof: The netlog check from LEAN-T8 shows no variations requests.

### LEAN-T6 Build the bhahma://performance WebUI
- Satisfies: LEAN-R9
- Proof: The `PerformancePage*` browser test toggles a pref and a feature, and the restart banner shows.

### LEAN-T7 Add the optional toolbar memory indicator
- Satisfies: LEAN-R12
- Proof: Browser test: the view exists only when the pref is on. Manual check of its timer cadence.

### LEAN-T8 Write bench_memory.ps1, bench_urls.txt, idle_allowlist.txt and the idle netlog check
- Satisfies: LEAN-R10, LEAN-R11
- Proof: The scripts produce a CSV and an allowlist diff for both Bhahma and stock builds.

### LEAN-T9 Run the memory benchmark against stock Chromium
- Satisfies: LEAN-R1, LEAN-R10
- Proof: Ratio ≤ 0.70, recorded in Evidence with the date and tag.

### LEAN-T10 Keep chrome://discards working (Memory Saver diagnosis page)
- Satisfies: LEAN-R1
- Proof: DiscardsBrowserTest (TabsHaveSiteEngagement, DiscardsPageLoads). Upstream 160.0.8195.19 crashed the browser on chrome://discards because the WebUI toolbar's off-the-record top-chrome profile has no SiteEngagementService; patch 0026 adds the null check.
