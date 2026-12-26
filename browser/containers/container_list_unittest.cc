// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "elvind/containers/container_list.h"

#include <string>
#include <utility>

#include "testing/gtest/include/gtest/gtest.h"

namespace elvind::containers {
namespace {

base::DictValue Entry(std::string_view id, std::string_view name) {
  return base::DictValue()
      .Set("id", id)
      .Set("name", name)
      .Set("color", "green")
      .Set("icon", "bank");
}

TEST(ElvindContainerListTest, OnlySafeIdsBecomeFolders) {
  EXPECT_TRUE(IsValidId("personal"));
  EXPECT_TRUE(IsValidId("0b1c2d3e-1111-4222-8333-444455556666"));
  for (const char* id :
       {"", ".", "..", "a/b", "a\\b", "../work", "Work", "a b", "a.b", "c:",
        "0b1c2d3e-1111-4222-8333-4444555566667"}) {
    EXPECT_FALSE(IsValidId(id)) << id;
  }
}

TEST(ElvindContainerListTest, TemporaryIds) {
  const std::string id = CreateTemporaryId();
  EXPECT_TRUE(IsTemporaryId(id));
  EXPECT_TRUE(IsValidId(id));
  EXPECT_NE(id, CreateTemporaryId());
  EXPECT_FALSE(IsTemporaryId("personal"));
  EXPECT_FALSE(IsTemporaryId("0b1c2d3e-1111-4222-8333-444455556666"));
}

TEST(ElvindContainerListTest, RoundTrip) {
  const std::vector<Container> containers = {
      {"personal", u"Personale", "blue", "person"},
      {"work", u"<b>A & \"B\"</b>", "orange", "work"},
  };
  EXPECT_EQ(containers, ParseContainers(ContainersToValue(containers)));
}

TEST(ElvindContainerListTest, LeavesOutWhatCannotBeUsed) {
  base::ListValue list;
  list.Append("text");
  list.Append(base::DictValue().Set("name", "no id"));
  list.Append(Entry("../work", "path"));
  list.Append(Entry("t-1", "temporary"));
  list.Append(Entry("work", "first"));
  list.Append(Entry("work", "second"));
  list.Append(base::DictValue().Set("id", "bare").Set("color", "none"));
  const std::vector<Container> containers = ParseContainers(list);
  ASSERT_EQ(2u, containers.size());
  EXPECT_EQ(u"first", containers[0].name);
  EXPECT_EQ("green", containers[0].color);
  EXPECT_EQ("bank", containers[0].icon);
  EXPECT_EQ("bare", containers[1].id);
  EXPECT_EQ("blue", containers[1].color);
  EXPECT_EQ("person", containers[1].icon);
}

TEST(ElvindContainerListTest, NoMoreThanTheMenusHold) {
  base::ListValue list;
  for (size_t i = 0; i < kMaxContainers + 5; ++i) {
    list.Append(Entry("c" + std::to_string(i), "name"));
  }
  EXPECT_EQ(kMaxContainers, ParseContainers(list).size());
}

TEST(ElvindContainerListTest, CleanName) {
  EXPECT_EQ(u"A & <B>", CleanName(u"  A &\n <B>\t"));
  EXPECT_EQ(u"", CleanName(u" \n "));
  EXPECT_EQ(std::u16string(30, 'x'), CleanName(std::u16string(31, 'x')));
  // The emoji is two units long: it does not fit whole.
  EXPECT_EQ(std::u16string(29, 'x'),
            CleanName(std::u16string(29, 'x') + u"\U0001F600"));
}

TEST(ElvindContainerListTest, Colors) {
  EXPECT_EQ(0xFF2F7FE6u, GetColor("blue"));
  EXPECT_EQ(GetColor(kTemporaryColor), GetColor("no such color"));
}

}  // namespace
}  // namespace elvind::containers
