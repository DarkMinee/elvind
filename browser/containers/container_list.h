// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The list of containers as it is kept in the profile preferences (ADR 16):
// what is in it and what may not be. No browser code, so that it can be tested
// alone.

#ifndef ELVIND_CONTAINERS_CONTAINER_LIST_H_
#define ELVIND_CONTAINERS_CONTAINER_LIST_H_

#include <stddef.h>
#include <stdint.h>

#include <string>
#include <string_view>
#include <vector>

#include "base/containers/span.h"
#include "base/values.h"

namespace elvind::containers {

struct Container {
  // Part of the folder name on disk and of the saved session: never changes.
  std::string id;
  // Written by the user: text, never markup.
  std::u16string name;
  // One of GetColorIds() and of GetIconIds().
  std::string color;
  std::string icon;
  // Another device of the sync chain deleted it. Here it stays, with its data,
  // until the user says what to do.
  bool removed_elsewhere = false;

  bool operator==(const Container&) const = default;
};

inline constexpr size_t kMaxNameLength = 30;
// The menus have a command for each.
inline constexpr size_t kMaxContainers = 40;

inline constexpr char kTemporaryColor[] = "gray";
inline constexpr char kTemporaryIcon[] = "temporary";

// Whether `id` can become a folder name: only [a-z0-9-], 36 at most.
bool IsValidId(std::string_view id);

// Temporary containers have ids of their own, that never are in the list.
std::string CreateTemporaryId();
bool IsTemporaryId(std::string_view id);

// In the order they are offered in.
base::span<const std::string_view> GetColorIds();
base::span<const std::string_view> GetIconIds();
bool IsColor(std::string_view id);
bool IsIcon(std::string_view id);

// 0xAARRGGBB. Gray for a color that is not in the list.
uint32_t GetColor(std::string_view color);

// `name` on one line, without spaces around it, at most kMaxNameLength.
std::u16string CleanName(std::u16string_view name);

// Leaves out the entries that cannot be used and the ids seen already. An
// unknown color or icon becomes the first one.
std::vector<Container> ParseContainers(const base::ListValue& list);
base::ListValue ContainersToValue(base::span<const Container> containers);

}  // namespace elvind::containers

#endif  // ELVIND_CONTAINERS_CONTAINER_LIST_H_
