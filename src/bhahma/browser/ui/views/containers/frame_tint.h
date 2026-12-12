// Copyright 2026 The Bhahma Authors.
//
// The prod / staging window frame tint (GUARD-R2). Hook patch 0020 passes
// BrowserFrameView's frame colour through TintFrameColor(), and drops a theme's
// frame image while a tint is on, so the tint shows with any theme. The
// account chip calls RefreshFrameTint() when the active tab's identity
// changes, so the frame repaints on tab switches and environment changes.

#ifndef BHAHMA_BROWSER_UI_VIEWS_CONTAINERS_FRAME_TINT_H_
#define BHAHMA_BROWSER_UI_VIEWS_CONTAINERS_FRAME_TINT_H_

#include <optional>

#include "third_party/skia/include/core/SkColor.h"

namespace content {
class WebContents;
}

namespace views {
class Widget;
}

namespace bhahma {

// The minimum contrast between the tinted frame and the theme's frame
// (GUARD-R2 AC1).
inline constexpr float kMinFrameTintContrast = 3.0f;

// Mixes `tint` into `frame` at 60%, then darkens (light frames) or lightens
// (dark frames) until the result contrasts at least 3:1 with `frame`.
SkColor MixFrameTint(SkColor tint, SkColor frame);

// The frame colour to paint: `frame` tinted when `active_contents` is a prod
// or staging container tab, else `frame` unchanged.
SkColor TintFrameColor(content::WebContents* active_contents, SkColor frame);
// Whether `active_contents` tints the frame.
bool HasFrameTint(content::WebContents* active_contents);

// Repaints `widget`'s frame.
void RefreshFrameTint(views::Widget* widget);

}  // namespace bhahma

#endif  // BHAHMA_BROWSER_UI_VIEWS_CONTAINERS_FRAME_TINT_H_
