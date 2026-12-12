// Copyright 2026 The Bhahma Authors.

#include "bhahma/browser/ui/views/containers/frame_tint.h"

#include "bhahma/browser/containers/container_identity.h"
#include "ui/gfx/color_utils.h"
#include "ui/views/widget/widget.h"
#include "ui/views/window/non_client_view.h"

namespace bhahma {

namespace {

std::optional<SkColor> TintFor(content::WebContents* contents) {
  std::optional<containers::ContainerIdentity> identity =
      containers::IdentityForContents(contents);
  return identity ? containers::EnvTint(identity->env) : std::nullopt;
}

}  // namespace

SkColor MixFrameTint(SkColor tint, SkColor frame) {
  const SkColor toward = color_utils::IsDark(frame) ? SK_ColorWHITE
                                                    : SK_ColorBLACK;
  SkColor mixed = color_utils::AlphaBlend(tint, frame, 0.6f);
  // Each step moves 15% of the way to black (light frames) or white (dark
  // ones). That extreme contrasts more than 4.5:1 with the frame, so the loop
  // ends well before the cap.
  for (int step = 0; step < 30 && color_utils::GetContrastRatio(mixed, frame) <
                                      kMinFrameTintContrast;
       ++step) {
    mixed = color_utils::AlphaBlend(toward, mixed, 0.15f);
  }
  return SkColorSetA(mixed, SK_AlphaOPAQUE);
}

SkColor TintFrameColor(content::WebContents* active_contents, SkColor frame) {
  const std::optional<SkColor> tint = TintFor(active_contents);
  return tint ? MixFrameTint(*tint, frame) : frame;
}

bool HasFrameTint(content::WebContents* active_contents) {
  return TintFor(active_contents).has_value();
}

void RefreshFrameTint(views::Widget* widget) {
  if (!widget || !widget->non_client_view()) {
    return;
  }
  if (views::View* frame_view = widget->non_client_view()->frame_view()) {
    frame_view->SchedulePaint();
  }
}

}  // namespace bhahma
