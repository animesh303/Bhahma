// Copyright 2026 The Bhahma Authors.
//
// The container colour band on tabs (CONT-R6, GUARD-R2). Hook patch 0019
// calls PaintContainerBand() from the horizontal Tab and the vertical TabView
// after they paint their background. Normal tabs paint nothing.

#ifndef BHAHMA_BROWSER_UI_VIEWS_CONTAINERS_TAB_BAND_H_
#define BHAHMA_BROWSER_UI_VIEWS_CONTAINERS_TAB_BAND_H_

#include <optional>
#include <string>

#include "third_party/skia/include/core/SkColor.h"

namespace gfx {
class Canvas;
class Rect;
}  // namespace gfx

namespace tabs {
class TabInterface;
}

namespace bhahma {

// The band colour for `tab`, or nullopt for a normal tab.
std::optional<SkColor> ContainerBandColor(const tabs::TabInterface* tab,
                                          bool active);

// Paints the band inside `bounds` (the tab's local bounds): a bar on the
// leading edge for vertical tabs, along the bottom for horizontal ones.
// The title a tab shows (CONT-R6 AC3): "<account name> · <region> · <title>"
// for a container tab, so several consoles with the same page title can be
// told apart in the rail and strip. The account name is the container's name
// from settings, else the one the console showed, else the profile. A
// trailing " | <region>" in the page title is dropped, as the label has it.
// Other tabs keep `title`.
std::u16string ContainerTabTitle(const tabs::TabInterface* tab,
                                 std::u16string title);

void PaintContainerBand(gfx::Canvas* canvas,
                        const gfx::Rect& bounds,
                        const tabs::TabInterface* tab,
                        bool vertical,
                        bool active);

}  // namespace bhahma

#endif  // BHAHMA_BROWSER_UI_VIEWS_CONTAINERS_TAB_BAND_H_
