// Copyright 2026 The Bhahma Authors.
//
// The AWS side panel entry (PANEL-R1). Each window gets a coordinator, created
// and destroyed by hook patch 0023 in browser_window_features.cc; it registers
// the "AWS" side panel entry while AWS mode is on and removes it when AWS
// mode goes off. The entry's view (and so the chrome://bhahma-aws-panel
// renderer and any CLI process) is only created when the panel opens
// (PANEL-R1 AC1); closing the panel destroys it, which kills the processes
// (AC2). Hook patch 0012 adds the entry's action item to BrowserActions.

#ifndef BHAHMA_BROWSER_UI_VIEWS_SIDE_PANEL_AWS_SIDE_PANEL_H_
#define BHAHMA_BROWSER_UI_VIEWS_SIDE_PANEL_AWS_SIDE_PANEL_H_

#include <memory>

namespace actions {
class ActionItem;
}

class BrowserWindowInterface;

namespace bhahma::aws_panel {

void CreateAwsSidePanelCoordinator(BrowserWindowInterface* window);
void DestroyAwsSidePanelCoordinator(BrowserWindowInterface* window);

// The action for the side panel header and toolbar (kActionSidePanelShowBhahmaAws).
std::unique_ptr<actions::ActionItem> CreateAwsSidePanelAction(
    BrowserWindowInterface* window);

// Whether the window offers the AWS entry (AWS mode on).
bool IsAwsSidePanelAvailable(BrowserWindowInterface* window);
// Opens the AWS panel, or closes it if it is showing. False when the entry
// is not available.
bool ToggleAwsSidePanel(BrowserWindowInterface* window);

}  // namespace bhahma::aws_panel

#endif  // BHAHMA_BROWSER_UI_VIEWS_SIDE_PANEL_AWS_SIDE_PANEL_H_
