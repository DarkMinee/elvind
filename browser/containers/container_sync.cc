// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "elvind/containers/container_sync.h"

#include <algorithm>
#include <map>
#include <string>
#include <string_view>
#include <utility>

#include "base/json/json_writer.h"
#include "base/strings/utf_string_conversions.h"

namespace elvind::containers {

namespace {

// The sections of the dictionary.
constexpr char kContainers[] = "containers";
constexpr char kSites[] = "sites";
constexpr char kOptions[] = "options";

// The keys of an entry. An entry with the time alone is about something that
// was deleted.
constexpr char kTime[] = "t";
constexpr char kName[] = "name";
constexpr char kColor[] = "color";
constexpr char kIcon[] = "icon";
constexpr char kPosition[] = "position";
constexpr char kContainer[] = "container";
constexpr char kValue[] = "value";

// The entry of kOptions.
constexpr char kEnabled[] = "enabled";

double GetTime(const base::DictValue& entry) {
  return entry.FindDouble(kTime).value_or(0);
}

bool IsDeleted(const base::DictValue& entry) {
  return entry.size() == 1;
}

// Whether `a` wins over `b`. With the same time, any rule will do if it is the
// same on all the devices.
bool IsNewer(const base::DictValue& a, const base::DictValue& b) {
  if (GetTime(a) != GetTime(b)) {
    return GetTime(a) > GetTime(b);
  }
  if (IsDeleted(a) != IsDeleted(b)) {
    return IsDeleted(a);
  }
  return base::WriteJson(a).value_or(std::string()) >
         base::WriteJson(b).value_or(std::string());
}

const base::DictValue* FindEntry(const base::DictValue& state,
                                 std::string_view section,
                                 std::string_view key) {
  const base::DictValue* const entries = state.FindDict(section);
  return entries ? entries->FindDict(key) : nullptr;
}

// Writes the entry, always later than the one that was there: the clocks of the
// devices are not the same.
void SetEntry(base::DictValue& state,
              std::string_view section,
              std::string_view key,
              base::DictValue entry,
              base::Time now) {
  double time = static_cast<double>(now.InMillisecondsSinceUnixEpoch());
  if (const base::DictValue* const old = FindEntry(state, section, key)) {
    time = std::max(time, GetTime(*old) + 1);
  }
  entry.Set(kTime, time);
  state.EnsureDict(section)->Set(key, std::move(entry));
}

struct Placed {
  int position;
  Container container;
};

// The containers of `state`, with their places.
std::vector<Placed> GetPlaced(const base::DictValue& state,
                              base::span<const Container> initial) {
  std::map<std::string, Placed> placed;
  for (size_t i = 0; i < initial.size(); ++i) {
    placed.emplace(initial[i].id, Placed{static_cast<int>(i), initial[i]});
  }
  if (const base::DictValue* const entries = state.FindDict(kContainers)) {
    for (const auto [id, value] : *entries) {
      const base::DictValue* const entry = value.GetIfDict();
      if (!entry || !IsValidId(id) || IsTemporaryId(id)) {
        continue;
      }
      if (IsDeleted(*entry)) {
        placed.erase(id);
        continue;
      }
      const std::string* const name = entry->FindString(kName);
      const std::string* const color = entry->FindString(kColor);
      const std::string* const icon = entry->FindString(kIcon);
      Container container{
          .id = id,
          .name = name ? CleanName(base::UTF8ToUTF16(*name)) : std::u16string(),
          .color =
              std::string(color && IsColor(*color) ? *color : GetColorIds()[0]),
          .icon = std::string(icon && IsIcon(*icon) ? *icon : GetIconIds()[0])};
      placed.insert_or_assign(id, Placed{entry->FindInt(kPosition).value_or(0),
                                         std::move(container)});
    }
  }
  std::vector<Placed> sorted;
  for (auto& [id, item] : placed) {
    sorted.push_back(std::move(item));
  }
  // The map is in order of id: with the same place, it is the same everywhere.
  std::ranges::stable_sort(sorted, {}, &Placed::position);
  if (sorted.size() > kMaxContainers) {
    sorted.erase(sorted.begin() + kMaxContainers, sorted.end());
  }
  return sorted;
}

}  // namespace

base::Time GetFirstSyncTime() {
  return base::Time::UnixEpoch() + base::Milliseconds(1);
}

base::DictValue MergeSyncState(const base::DictValue& a,
                               const base::DictValue& b) {
  base::DictValue merged;
  for (const base::DictValue* const state : {&a, &b}) {
    for (const auto [section, value] : *state) {
      const base::DictValue* const entries = value.GetIfDict();
      if (!entries) {
        continue;
      }
      for (const auto [key, entry_value] : *entries) {
        const base::DictValue* const entry = entry_value.GetIfDict();
        if (!entry || GetTime(*entry) <= 0) {
          continue;
        }
        const base::DictValue* const old = FindEntry(merged, section, key);
        if (!old || IsNewer(*entry, *old)) {
          merged.EnsureDict(section)->Set(key, entry->Clone());
        }
      }
    }
  }
  return merged;
}

std::vector<Container> GetSyncedContainers(
    const base::DictValue& state,
    base::span<const Container> initial) {
  std::vector<Container> containers;
  for (Placed& item : GetPlaced(state, initial)) {
    containers.push_back(std::move(item.container));
  }
  return containers;
}

SiteRules GetSyncedSiteRules(const base::DictValue& state) {
  base::DictValue rules;
  if (const base::DictValue* const entries = state.FindDict(kSites)) {
    for (const auto [site, value] : *entries) {
      const base::DictValue* const entry = value.GetIfDict();
      const std::string* const id =
          entry ? entry->FindString(kContainer) : nullptr;
      if (id) {
        rules.Set(site, *id);
      }
    }
  }
  return ParseSiteRules(rules);
}

std::optional<bool> GetSyncedEnabled(const base::DictValue& state) {
  const base::DictValue* const entry = FindEntry(state, kOptions, kEnabled);
  return entry ? entry->FindBool(kValue) : std::nullopt;
}

bool RecordContainers(base::DictValue& state,
                      base::span<const Container> containers,
                      base::span<const Container> initial,
                      base::Time now) {
  const std::vector<Placed> before = GetPlaced(state, initial);
  const auto id_of = [](const Placed& item) -> const std::string& {
    return item.container.id;
  };
  int last_position = -1;
  for (const Placed& item : before) {
    last_position = std::max(last_position, item.position);
  }
  bool changed = false;
  for (const Container& container : containers) {
    if (container.removed_elsewhere) {
      continue;
    }
    const auto old = std::ranges::find(before, container.id, id_of);
    if (old != before.end() && old->container == container) {
      continue;
    }
    SetEntry(state, kContainers, container.id,
             base::DictValue()
                 .Set(kName, base::UTF16ToUTF8(container.name))
                 .Set(kColor, container.color)
                 .Set(kIcon, container.icon)
                 .Set(kPosition,
                      old != before.end() ? old->position : ++last_position),
             now);
    changed = true;
  }
  for (const Placed& item : before) {
    if (!std::ranges::contains(containers, item.container.id, &Container::id)) {
      SetEntry(state, kContainers, item.container.id, base::DictValue(), now);
      changed = true;
    }
  }
  return changed;
}

bool RecordSiteRules(base::DictValue& state,
                     const SiteRules& rules,
                     base::Time now) {
  const SiteRules before = GetSyncedSiteRules(state);
  bool changed = false;
  for (const auto& [site, id] : rules) {
    const auto old = before.find(site);
    if (old == before.end() || old->second != id) {
      SetEntry(state, kSites, site, base::DictValue().Set(kContainer, id), now);
      changed = true;
    }
  }
  for (const auto& [site, id] : before) {
    if (!rules.contains(site)) {
      SetEntry(state, kSites, site, base::DictValue(), now);
      changed = true;
    }
  }
  return changed;
}

bool RecordEnabled(base::DictValue& state, bool enabled, base::Time now) {
  if (GetSyncedEnabled(state) == enabled) {
    return false;
  }
  SetEntry(state, kOptions, kEnabled, base::DictValue().Set(kValue, enabled),
           now);
  return true;
}

}  // namespace elvind::containers
