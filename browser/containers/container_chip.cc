// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "elvind/containers/container_chip.h"

#include "base/functional/bind.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/grit/generated_resources.h"
#include "components/tabs/public/tab_interface.h"
#include "content/public/browser/web_contents.h"
#include "elvind/containers/container_actions.h"
#include "elvind/containers/container_list.h"
#include "elvind/containers/container_menu_model.h"
#include "elvind/containers/container_store.h"
#include "elvind/containers/containers.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/base/models/image_model.h"
#include "ui/base/mojom/menu_source_type.mojom.h"
#include "ui/color/color_id.h"
#include "ui/gfx/color_utils.h"
#include "ui/gfx/geometry/insets.h"
#include "ui/views/accessibility/view_accessibility.h"
#include "ui/views/animation/ink_drop.h"
#include "ui/views/background.h"
#include "ui/views/border.h"
#include "ui/views/controls/highlight_path_generator.h"
#include "ui/views/controls/menu/menu_runner.h"

namespace elvind::containers {

namespace {

constexpr int kRadius = 5;
constexpr int kPadding = 7;
constexpr int kGap = 5;
constexpr int kIconSize = 13;
constexpr int kFontSize = 13;
// A long name ends with an ellipsis.
constexpr int kMaxWidth = 150;
constexpr SkAlpha kBackgroundAlpha = 0.18 * 255;

}  // namespace

ContainerChip::ContainerChip() {
  SetCallback(
      base::BindRepeating(&ContainerChip::ShowMenu, base::Unretained(this)));
  SetBorder(views::CreateEmptyBorder(gfx::Insets::VH(0, kPadding)));
  SetMinSize(gfx::Size());
  SetMaxSize(gfx::Size(kMaxWidth, kHeight));
  SetImageLabelSpacing(kGap);
  label()->SetFontList(gfx::FontList().DeriveWithSizeDelta(
      kFontSize - gfx::FontList().GetFontSize()));
  SetFocusBehavior(FocusBehavior::ACCESSIBLE_ONLY);
  views::InstallRoundRectHighlightPathGenerator(this, gfx::Insets(), kRadius);
  SetVisible(false);
}

ContainerChip::~ContainerChip() = default;

void ContainerChip::Watch(content::WebContents* contents) {
  if (contents != contents_.get()) {
    contents_ = contents ? contents->GetWeakPtr() : nullptr;
    ContainerStore* const store =
        contents ? ContainerStore::From(contents->GetBrowserContext())
                 : nullptr;
    // Name and colour can change in Settings.
    changed_subscription_ =
        store ? store->RegisterOnChanged(base::BindRepeating(
                    &ContainerChip::Refresh, base::Unretained(this)))
              : base::CallbackListSubscription();
    // A tab of an open group may come from another device before its container
    // does. It is done here because every window has a chip: the first one
    // opens the tabs of all.
    synced_subscription_ =
        store ? store->RegisterOnSynced(base::BindRepeating(
                    &OpenMissingTabs,
                    base::Unretained(Profile::FromBrowserContext(
                        contents->GetBrowserContext()))))
              : base::CallbackListSubscription();
  }
  Refresh();
}

void ContainerChip::OnThemeChanged() {
  LabelButton::OnThemeChanged();
  Refresh();
}

void ContainerChip::Refresh() {
  const Container* const container =
      contents_ ? GetContainer(contents_.get()) : nullptr;
  SetVisible(container);
  if (!container) {
    return;
  }
  const SkColor color = GetColor(container->color);
  SetText(container->name);
  SetImageModel(views::Button::STATE_NORMAL,
                ui::ImageModel::FromVectorIcon(
                    GetContainerIcon(container->icon), color, kIconSize));
  SetBackground(views::CreateRoundedRectBackground(
      SkColorSetA(color, kBackgroundAlpha), kRadius));
  const std::u16string label =
      l10n_util::GetStringFUTF16(IDS_ELVIND_CONTAINER_CHIP, container->name);
  GetViewAccessibility().SetName(label);
  SetTooltipText(label);
  PreferredSizeChanged();
}

void ContainerChip::ShowMenu() {
  tabs::TabInterface* const tab =
      contents_ ? tabs::TabInterface::MaybeGetFromContents(contents_.get())
                : nullptr;
  std::unique_ptr<ui::SimpleMenuModel> menu =
      tab ? CreateReopenMenu(tab) : nullptr;
  if (!menu) {
    return;
  }
  menu_runner_.reset();
  menu_model_ = std::move(menu);
  menu_model_->InsertTitleWithStringIdAt(0, IDS_ELVIND_CONTAINER_REOPEN);
  menu_runner_ = std::make_unique<views::MenuRunner>(
      menu_model_.get(), views::MenuRunner::HAS_MNEMONICS);
  menu_runner_->RunMenuAt(GetWidget(), nullptr, GetBoundsInScreen(),
                          views::MenuAnchorPosition::kTopRight,
                          ui::mojom::MenuSourceType::kNone);
}

BEGIN_METADATA(ContainerChip)
END_METADATA

}  // namespace elvind::containers
