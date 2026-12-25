// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// "Icon" in the editor of a tab group: the first letter of the name, or one of
// the icons of group_icons.h. One is always chosen, like a colour.

#ifndef ELVIND_TABS_GROUP_ICON_PICKER_H_
#define ELVIND_TABS_GROUP_ICON_PICKER_H_

#include <string_view>
#include <vector>

#include "base/functional/callback.h"
#include "base/memory/raw_ptr.h"
#include "ui/base/metadata/metadata_header_macros.h"
#include "ui/views/view.h"

namespace views {
class Label;
}

namespace elvind::tabs {

class GroupIconPicker : public views::View {
  METADATA_HEADER(GroupIconPicker, views::View)

 public:
  // Gets the id of the icon, empty for the first letter.
  using PickedCallback = base::RepeatingCallback<void(std::string_view)>;

  // `picked` is the id of the icon the group has, empty for none.
  GroupIconPicker(std::u16string_view name,
                  std::string_view picked,
                  PickedCallback callback);
  GroupIconPicker(const GroupIconPicker&) = delete;
  GroupIconPicker& operator=(const GroupIconPicker&) = delete;
  ~GroupIconPicker() override;

  // The first choice shows the letter of the name.
  void SetGroupName(std::u16string_view name);

  // views::View:
  gfx::Size CalculatePreferredSize(
      const views::SizeBounds& available_size) const override;
  void Layout(PassKey) override;
  views::View* GetSelectedViewForGroup(int group) override;

 private:
  class Choice;

  void Pick(size_t index);

  const PickedCallback callback_;
  raw_ptr<views::Label> title_ = nullptr;
  // The first letter, then the icons.
  std::vector<raw_ptr<Choice, VectorExperimental>> choices_;
};

}  // namespace elvind::tabs

#endif  // ELVIND_TABS_GROUP_ICON_PICKER_H_
