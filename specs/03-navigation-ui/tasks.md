# 03 Navigation UI: tasks

### NAV-T1 Spike: check upstream vertical tabs and split view in the pinned tag
Record the result in design.md.
- Satisfies: NAV-R1, NAV-R6
- Proof: A design.md section "Spike result" with the feature names and the decision.

### NAV-T2 Make upstream vertical tabs the default (was: build the rail view)
Per the NAV-T1 spike, the rail is upstream's vertical tab strip, so tab add, remove, move, group and pin are upstream's and covered by its tests.
- Satisfies: NAV-R1, NAV-R3
- Proof: `NavDefaultsBrowserTest` (VerticalRailByDefault, SwitchToHorizontal, SingleRowTopChrome).

### NAV-T3 Present tab groups as Spaces in the rail
- Satisfies: NAV-R2
- Proof: Upstream vertical tabs show tab groups as collapsible named, coloured sections (no Bhahma code). Manual check with a tab-group extension.

### NAV-T4 Add the Focus mode controller and command
- Satisfies: NAV-R4
- Proof: The `FocusMode*` browser test (hide and restore with the rail, commands stay enabled, Ctrl+L reveals, per window), plus a manual check of the pointer reveal at the top and left edges.

### NAV-T5 Write the fuzzy_match component and unit tests
- Satisfies: NAV-R5
- Proof: `bhahma_unittests --gtest_filter=FuzzyMatch*`, plus a perf test of 10k entries in under 50 ms.

### NAV-T6 Build the palette WebUI, the Mojo handler and the core providers
- Satisfies: NAV-R5
- Proof: The `PaletteBrowserTest` browser tests; the open latency is logged by `PaletteBrowserTest.OpensAndCloses`.

### NAV-T7 Enable split view
- Satisfies: NAV-R6
- Proof: `NavDefaultsBrowserTest.SplitViewAvailable`, plus a manual check.

### NAV-T8 Build the local NTP WebUI
- Satisfies: NAV-R7
- Proof: `BhahmaNtpBrowserTest` (NewTabIsLocalNtp, NoNetworkRequests, RestoresRecentlyClosed) and `BhahmaNtpUpstreamBrowserTest`. Manual FCP check.

### NAV-T9 Add the MRU tracker and Ctrl+Tab overlay
- Satisfies: NAV-R8
- Proof: The `MruTabs*` browser test.

### NAV-T10 Add link hints (optional)
- Satisfies: NAV-R9
- Proof: A manual check, plus a browser test that no script is registered while the pref is off.

### NAV-T11 Add the colour mixer and theme verification
- Satisfies: NAV-R10
- Proof: Manual check with two CWS themes, with screenshots attached in Evidence.
