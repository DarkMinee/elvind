// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "elvind/containers/container_sync.h"

#include <string>
#include <vector>

#include "base/strings/string_number_conversions.h"
#include "base/time/time.h"
#include "base/values.h"
#include "testing/gtest/include/gtest/gtest.h"

namespace elvind::containers {
namespace {

base::Time At(int seconds) {
  return base::Time::UnixEpoch() + base::Days(20000) + base::Seconds(seconds);
}

std::vector<Container> Initial() {
  return {{"personal", u"Personal", "blue", "person"},
          {"work", u"Work", "orange", "work"}};
}

std::vector<std::string> Ids(const std::vector<Container>& containers) {
  std::vector<std::string> ids;
  for (const Container& container : containers) {
    ids.push_back(container.id);
  }
  return ids;
}

using Strings = std::vector<std::string>;

// What a device does: it has a list, changes it, and hears from the others.
struct Device {
  std::vector<Container> list = Initial();
  base::DictValue state;

  bool Record(base::Time now) {
    return RecordContainers(state, list, Initial(), now);
  }
  void Hear(const Device& other) {
    state = MergeSyncState(state, other.state);
    list = GetSyncedContainers(state, Initial());
  }
};

TEST(ElvindContainerSyncTest, UntouchedInitialContainersAreNotSent) {
  Device a;
  EXPECT_FALSE(a.Record(At(1)));
  EXPECT_TRUE(a.state.empty());
  EXPECT_EQ(GetSyncedContainers(a.state, Initial()), Initial());
}

TEST(ElvindContainerSyncTest, TwoDevicesThatCreateOneEachEndWithBoth) {
  Device a;
  Device b;
  a.list.push_back({"aaa", u"A", "green", "bank"});
  b.list.push_back({"bbb", u"B", "pink", "shopping"});
  EXPECT_TRUE(a.Record(At(1)));
  EXPECT_TRUE(b.Record(At(2)));
  const base::DictValue a_before = a.state.Clone();
  a.Hear(b);
  EXPECT_EQ(MergeSyncState(b.state, a_before), a.state);
  b.Hear(a);
  EXPECT_EQ(a.state, b.state);
  EXPECT_EQ(a.list, b.list);
  EXPECT_EQ(Ids(a.list), (Strings{"personal", "work", "aaa", "bbb"}));
  EXPECT_EQ(a.list[2], (Container{"aaa", u"A", "green", "bank"}));
  // Nothing left to say.
  EXPECT_FALSE(a.Record(At(3)));
  EXPECT_EQ(MergeSyncState(a.state, a.state), a.state);
}

TEST(ElvindContainerSyncTest, TheLastChangeWinsAndKeepsThePlace) {
  Device a;
  Device b;
  a.list[0].name = u"Old";
  b.list[0].name = u"New";
  b.Record(At(2));
  a.Record(At(1));
  a.Hear(b);
  EXPECT_EQ(a.list[0], (Container{"personal", u"New", "blue", "person"}));
  EXPECT_EQ(Ids(a.list), (Strings{"personal", "work"}));
}

TEST(ElvindContainerSyncTest, AChangeWinsAlsoWithAClockThatIsBehind) {
  Device a;
  Device b;
  a.list[0].name = u"First";
  a.Record(At(100));
  b.Hear(a);
  b.list[0].name = u"Second";
  EXPECT_TRUE(b.Record(At(1)));
  a.Hear(b);
  EXPECT_EQ(a.list[0].name, u"Second");
}

TEST(ElvindContainerSyncTest, DeletionsAreRemembered) {
  Device a;
  Device b;
  a.list.push_back({"aaa", u"A", "green", "bank"});
  a.Record(At(1));
  b.Hear(a);
  const base::DictValue old_state = a.state.Clone();
  // One of the first start too.
  std::erase_if(b.list, [](const Container& container) {
    return container.id != "personal";
  });
  EXPECT_TRUE(b.Record(At(2)));
  a.Hear(b);
  EXPECT_EQ(Ids(a.list), Strings{"personal"});
  // Not brought back by a device that was off in the meantime.
  EXPECT_EQ(MergeSyncState(old_state, a.state), a.state);
}

TEST(ElvindContainerSyncTest, DeletedElsewhereWaitsForTheUser) {
  Device a;
  Device b;
  b.list.pop_back();
  b.Record(At(1));
  a.state = MergeSyncState(a.state, b.state);
  a.list[1].removed_elsewhere = true;
  EXPECT_FALSE(a.Record(At(2)));
  // Kept: it comes back on the other device.
  a.list[1].removed_elsewhere = false;
  EXPECT_TRUE(a.Record(At(3)));
  b.Hear(a);
  EXPECT_EQ(Ids(b.list), (Strings{"personal", "work"}));
}

TEST(ElvindContainerSyncTest, SameTimeSameResult) {
  Device a;
  Device b;
  a.list[0].name = u"A";
  b.list[0].name = u"B";
  a.list[1].name = u"A";
  b.list.pop_back();
  a.Record(At(1));
  b.Record(At(1));
  const base::DictValue merged = MergeSyncState(a.state, b.state);
  EXPECT_EQ(merged, MergeSyncState(b.state, a.state));
  // A deletion wins.
  EXPECT_EQ(Ids(GetSyncedContainers(merged, Initial())), Strings{"personal"});
}

TEST(ElvindContainerSyncTest, NoMoreThanTheLimit) {
  Device a;
  Device b;
  for (size_t i = 0; i < kMaxContainers - 2; ++i) {
    a.list.push_back({"a" + base::NumberToString(i), u"A", "blue", "person"});
    b.list.push_back({"b" + base::NumberToString(i), u"B", "blue", "person"});
  }
  a.Record(At(1));
  b.Record(At(1));
  a.Hear(b);
  b.Hear(a);
  EXPECT_EQ(a.list.size(), kMaxContainers);
  EXPECT_EQ(a.list, b.list);
  // Those left out were not deleted by the user.
  EXPECT_FALSE(a.Record(At(2)));
}

TEST(ElvindContainerSyncTest, LeavesOutWhatCannotBeUsed) {
  base::DictValue containers;
  containers.Set("../x", base::DictValue().Set("t", 5.0).Set("name", "X"));
  containers.Set("t-0123", base::DictValue().Set("t", 5.0).Set("name", "X"));
  containers.Set("text", "text");
  containers.Set("no-time", base::DictValue().Set("name", "X"));
  containers.Set("odd", base::DictValue()
                            .Set("t", 5.0)
                            .Set("name", " two\nlines ")
                            .Set("color", "none")
                            .Set("icon", 3));
  base::DictValue synced;
  synced.Set("containers", std::move(containers));
  synced.Set("sites", "text");
  const base::DictValue state = MergeSyncState(base::DictValue(), synced);
  const std::vector<Container> list = GetSyncedContainers(state, {});
  ASSERT_EQ(Ids(list), Strings{"odd"});
  EXPECT_EQ(list[0].name, CleanName(u" two\nlines "));
  EXPECT_TRUE(IsColor(list[0].color));
  EXPECT_TRUE(IsIcon(list[0].icon));
  EXPECT_TRUE(GetSyncedSiteRules(state).empty());
}

TEST(ElvindContainerSyncTest, SiteRules) {
  base::DictValue a;
  base::DictValue b;
  EXPECT_TRUE(RecordSiteRules(
      a, {{"example.com", "work"}, {"example.org", "work"}}, At(1)));
  EXPECT_TRUE(RecordSiteRules(b, {{"example.net", "personal"}}, At(1)));
  b = MergeSyncState(b, a);
  EXPECT_EQ(GetSyncedSiteRules(b), (SiteRules{{"example.com", "work"},
                                              {"example.net", "personal"},
                                              {"example.org", "work"}}));
  const SiteRules changed = {{"example.com", "personal"},
                             {"example.net", "personal"}};
  EXPECT_TRUE(RecordSiteRules(b, changed, At(2)));
  EXPECT_FALSE(RecordSiteRules(b, changed, At(3)));
  EXPECT_EQ(GetSyncedSiteRules(MergeSyncState(a, b)), changed);
}

TEST(ElvindContainerSyncTest, Switch) {
  base::DictValue a;
  EXPECT_EQ(GetSyncedEnabled(a), std::nullopt);
  EXPECT_TRUE(RecordEnabled(a, true, At(1)));
  EXPECT_FALSE(RecordEnabled(a, true, At(2)));
  base::DictValue b = a.Clone();
  EXPECT_TRUE(RecordEnabled(b, false, At(3)));
  EXPECT_EQ(GetSyncedEnabled(MergeSyncState(a, b)), false);
}

TEST(ElvindContainerSyncTest, WhatWasThereBeforeTheSyncIsTheOldest) {
  Device a;
  Device b;
  a.list[0].name = u"Before";
  a.Record(GetFirstSyncTime());
  b.list[0].name = u"After";
  b.Record(At(1));
  a.Hear(b);
  EXPECT_EQ(a.list[0].name, u"After");
}

}  // namespace
}  // namespace elvind::containers
