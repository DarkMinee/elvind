// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "elvind/containers/container_list.h"

#include <algorithm>

#include "base/strings/strcat.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "base/uuid.h"

namespace elvind::containers {

namespace {

constexpr size_t kMaxIdLength = 36;
constexpr char kTemporaryPrefix[] = "t-";

constexpr char kIdKey[] = "id";
constexpr char kNameKey[] = "name";
constexpr char kColorKey[] = "color";
constexpr char kIconKey[] = "icon";
constexpr char kRemovedElsewhereKey[] = "removed_elsewhere";

constexpr std::string_view kColors[] = {
    "blue", "orange", "green", "pink", "purple", "red", "teal", "olive",
};
constexpr uint32_t kColorValues[] = {
    0xFF2F7FE6, 0xFFEE7A1A, 0xFF27A35A, 0xFFE0489A,
    0xFF8A5CF0, 0xFFD9483B, 0xFF0F8F9C, 0xFF857022,
};
static_assert(std::size(kColors) == std::size(kColorValues));
constexpr uint32_t kGray = 0xFF7F7A8C;

constexpr std::string_view kIcons[] = {
    "person", "work", "bank", "shopping", "home", "study", "music", "places",
};

}  // namespace

bool IsValidId(std::string_view id) {
  return !id.empty() && id.size() <= kMaxIdLength &&
         std::ranges::all_of(id, [](char c) {
           return base::IsAsciiLower(c) || base::IsAsciiDigit(c) || c == '-';
         });
}

std::string CreateTemporaryId() {
  std::string uuid = base::Uuid::GenerateRandomV4().AsLowercaseString();
  std::erase(uuid, '-');
  return base::StrCat({kTemporaryPrefix, uuid});
}

bool IsTemporaryId(std::string_view id) {
  return id.starts_with(kTemporaryPrefix);
}

base::span<const std::string_view> GetColorIds() {
  return kColors;
}

base::span<const std::string_view> GetIconIds() {
  return kIcons;
}

bool IsColor(std::string_view id) {
  return std::ranges::contains(kColors, id);
}

bool IsIcon(std::string_view id) {
  return std::ranges::contains(kIcons, id);
}

uint32_t GetColor(std::string_view color) {
  const auto it = std::ranges::find(kColors, color);
  return it == std::end(kColors)
             ? kGray
             : base::span(kColorValues)[static_cast<size_t>(
                   it - std::begin(kColors))];
}

std::u16string CleanName(std::u16string_view name) {
  std::u16string clean = base::CollapseWhitespace(name, false);
  // Control characters could break the line of a menu.
  std::erase_if(clean, [](char16_t c) { return c < 0x20 || c == 0x7F; });
  if (clean.size() > kMaxNameLength) {
    clean.resize(kMaxNameLength);
    // Not half of a character made of two.
    if ((clean.back() & 0xFC00) == 0xD800) {
      clean.pop_back();
    }
  }
  base::TrimWhitespace(clean, base::TRIM_ALL, &clean);
  return clean;
}

std::vector<Container> ParseContainers(const base::ListValue& list) {
  std::vector<Container> containers;
  for (const base::Value& value : list) {
    const base::DictValue* const dict = value.GetIfDict();
    const std::string* const id = dict ? dict->FindString(kIdKey) : nullptr;
    if (!id || !IsValidId(*id) || IsTemporaryId(*id) ||
        std::ranges::contains(containers, *id, &Container::id) ||
        containers.size() == kMaxContainers) {
      continue;
    }
    const std::string* const name = dict->FindString(kNameKey);
    const std::string* const color = dict->FindString(kColorKey);
    const std::string* const icon = dict->FindString(kIconKey);
    containers.push_back(
        {.id = *id,
         .name = name ? CleanName(base::UTF8ToUTF16(*name)) : std::u16string(),
         .color = color && IsColor(*color) ? *color : std::string(kColors[0]),
         .icon = icon && IsIcon(*icon) ? *icon : std::string(kIcons[0]),
         .removed_elsewhere =
             dict->FindBool(kRemovedElsewhereKey).value_or(false)});
  }
  return containers;
}

base::ListValue ContainersToValue(base::span<const Container> containers) {
  base::ListValue list;
  for (const Container& container : containers) {
    auto dict = base::DictValue()
                    .Set(kIdKey, container.id)
                    .Set(kNameKey, base::UTF16ToUTF8(container.name))
                    .Set(kColorKey, container.color)
                    .Set(kIconKey, container.icon);
    if (container.removed_elsewhere) {
      dict.Set(kRemovedElsewhereKey, true);
    }
    list.Append(std::move(dict));
  }
  return list;
}

}  // namespace elvind::containers
