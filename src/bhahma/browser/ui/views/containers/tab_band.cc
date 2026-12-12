// Copyright 2026 The Bhahma Authors.

#include "bhahma/browser/ui/views/containers/tab_band.h"

#include <algorithm>

#include "base/strings/utf_string_conversions.h"
#include "bhahma/browser/containers/container_identity.h"
#include "cc/paint/paint_flags.h"
#include "components/tabs/public/tab_interface.h"
#include "ui/gfx/canvas.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/gfx/geometry/rect_f.h"

namespace bhahma {

namespace {
constexpr int kBandThickness = 3;
// Kept clear of the tab's rounded corners.
constexpr int kVerticalInset = 6;
constexpr int kHorizontalInset = 16;
}  // namespace

std::optional<SkColor> ContainerBandColor(const tabs::TabInterface* tab,
                                          bool active) {
  if (!tab) {
    return std::nullopt;
  }
  content::WebContents* contents =
      const_cast<tabs::TabInterface*>(tab)->GetContents();
  std::optional<containers::ContainerIdentity> identity =
      containers::IdentityForContents(contents);
  if (!identity) {
    return std::nullopt;
  }
  return identity->BandFor(active);
}

std::u16string ContainerTabTitle(const tabs::TabInterface* tab,
                                 std::u16string title) {
  if (!tab) {
    return title;
  }
  std::optional<containers::ContainerIdentity> identity =
      containers::IdentityForContents(
          const_cast<tabs::TabInterface*>(tab)->GetContents());
  if (!identity || identity->TabName().empty()) {
    return title;
  }
  std::u16string label = base::UTF8ToUTF16(identity->TabName());
  if (!identity->region.empty()) {
    const std::u16string region = base::UTF8ToUTF16(identity->region);
    label += u" \u00b7 " + region;
    const std::u16string suffix = u" | " + region;
    if (title.size() > suffix.size() && title.ends_with(suffix)) {
      title.resize(title.size() - suffix.size());
    }
  }
  return title.empty() ? label : label + u" \u00b7 " + title;
}

void PaintContainerBand(gfx::Canvas* canvas,
                        const gfx::Rect& bounds,
                        const tabs::TabInterface* tab,
                        bool vertical,
                        bool active) {
  const std::optional<SkColor> color = ContainerBandColor(tab, active);
  if (!color) {
    return;
  }
  gfx::Rect band;
  if (vertical) {
    band = gfx::Rect(bounds.x() + 2, bounds.y() + kVerticalInset,
                     kBandThickness,
                     std::max(0, bounds.height() - 2 * kVerticalInset));
  } else {
    band = gfx::Rect(bounds.x() + kHorizontalInset,
                     bounds.bottom() - kBandThickness - 1,
                     std::max(0, bounds.width() - 2 * kHorizontalInset),
                     kBandThickness);
  }
  if (band.IsEmpty()) {
    return;
  }
  cc::PaintFlags flags;
  flags.setAntiAlias(true);
  flags.setColor(*color);
  canvas->DrawRoundRect(gfx::RectF(band), kBandThickness / 2.0f, flags);
}

}  // namespace bhahma
