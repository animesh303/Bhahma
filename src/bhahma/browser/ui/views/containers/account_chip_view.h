// Copyright 2026 The Bhahma Authors.
//
// The account chip in the location bar (CONT-R6, GUARD-R2): profile, account,
// role and region of a container tab, "PROD" or "STAGING" in front for those
// environments. Hook patch 0018 adds it to LocationBarView's leading
// decorations and updates it whenever the location bar changes.

#ifndef BHAHMA_BROWSER_UI_VIEWS_CONTAINERS_ACCOUNT_CHIP_VIEW_H_
#define BHAHMA_BROWSER_UI_VIEWS_CONTAINERS_ACCOUNT_CHIP_VIEW_H_

#include <memory>
#include <optional>

#include "bhahma/browser/containers/container_identity.h"
#include "ui/base/metadata/metadata_header_macros.h"
#include "ui/views/controls/label.h"

namespace content {
class WebContents;
}

namespace bhahma {

class AccountChipView : public views::Label {
  METADATA_HEADER(AccountChipView, views::Label)

 public:
  AccountChipView();
  AccountChipView(const AccountChipView&) = delete;
  AccountChipView& operator=(const AccountChipView&) = delete;
  ~AccountChipView() override;

  // Shows the identity of `contents` (hidden for normal tabs). Returns
  // whether anything changed.
  bool Update(content::WebContents* contents);

  const std::optional<containers::ContainerIdentity>& identity() const {
    return identity_;
  }

  // views::Label:
  void OnThemeChanged() override;

 private:
  void ApplyColors();

  std::optional<containers::ContainerIdentity> identity_;
};

// Hook (patch 0018) helpers, so LocationBarView needs only views::View.
std::unique_ptr<views::View> CreateAccountChip();
// Returns whether the chip changed (the caller lays out again).
bool UpdateAccountChip(views::View* chip, content::WebContents* contents);

}  // namespace bhahma

#endif  // BHAHMA_BROWSER_UI_VIEWS_CONTAINERS_ACCOUNT_CHIP_VIEW_H_
