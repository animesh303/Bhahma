// Copyright 2026 The Bhahma Authors.

#include "bhahma/browser/ui/views/containers/account_chip_view.h"

#include "bhahma/browser/ui/views/containers/frame_tint.h"

#include "third_party/skia/include/core/SkColor.h"
#include "ui/accessibility/ax_enums.mojom.h"
#include "content/public/browser/web_contents.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/color/color_provider.h"
#include "ui/color/color_id.h"
#include "ui/gfx/color_utils.h"
#include "ui/gfx/geometry/insets.h"
#include "ui/views/accessibility/view_accessibility.h"
#include "ui/views/background.h"
#include "ui/views/border.h"
#include "ui/views/view_utils.h"

namespace bhahma {

namespace {
constexpr float kCornerRadius = 8.0f;
constexpr auto kPadding = gfx::Insets::VH(2, 8);
}  // namespace

AccountChipView::AccountChipView() {
  SetVisible(false);
  SetElideBehavior(gfx::ELIDE_TAIL);
  SetAutoColorReadabilityEnabled(false);
  SetBorder(views::CreateEmptyBorder(kPadding));
  GetViewAccessibility().SetRole(ax::mojom::Role::kStaticText);
}

AccountChipView::~AccountChipView() = default;

bool AccountChipView::Update(content::WebContents* contents) {
  std::optional<containers::ContainerIdentity> identity =
      containers::IdentityForContents(contents);
  const bool same =
      identity.has_value() == identity_.has_value() &&
      (!identity ||
       (identity->ChipText() == identity_->ChipText() &&
        identity->band == identity_->band && identity->env == identity_->env));
  if (same) {
    return false;
  }
  identity_ = std::move(identity);
  SetVisible(identity_.has_value());
  if (identity_) {
    SetText(identity_->ChipText());
    SetCustomTooltipText(identity_->AccessibleName());
    GetViewAccessibility().SetName(identity_->AccessibleName());
  } else {
    SetText(std::u16string());
    SetCustomTooltipText(std::u16string());
    GetViewAccessibility().SetName(
        std::string(), ax::mojom::NameFrom::kAttributeExplicitlyEmpty);
  }
  ApplyColors();
  return true;
}

void AccountChipView::OnThemeChanged() {
  views::Label::OnThemeChanged();
  ApplyColors();
}

void AccountChipView::ApplyColors() {
  if (!identity_ || !GetColorProvider()) {
    return;
  }
  // Prod and staging get a solid chip; other containers a light tint of their
  // colour behind the theme's text colour.
  const std::optional<SkColor> tint = containers::EnvTint(identity_->env);
  SkColor background;
  SkColor text;
  if (tint) {
    background = *tint;
    text = color_utils::GetColorWithMaxContrast(background);
  } else {
    const SkColor base =
        GetColorProvider()->GetColor(ui::kColorTextfieldBackground);
    background = color_utils::AlphaBlend(identity_->band, base, 0.25f);
    text = color_utils::GetColorWithMaxContrast(background);
  }
  SetBackground(views::CreateRoundedRectBackground(background, kCornerRadius));
  SetEnabledColor(text);
}

BEGIN_METADATA(AccountChipView)
END_METADATA

std::unique_ptr<views::View> CreateAccountChip() {
  return std::make_unique<AccountChipView>();
}

bool UpdateAccountChip(views::View* chip, content::WebContents* contents) {
  AccountChipView* account_chip = views::AsViewClass<AccountChipView>(chip);
  if (!account_chip || !account_chip->Update(contents)) {
    return false;
  }
  // The frame tint follows the same identity (GUARD-R2).
  RefreshFrameTint(account_chip->GetWidget());
  return true;
}

}  // namespace bhahma
