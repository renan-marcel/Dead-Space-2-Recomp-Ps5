#include "ds2_achievement_list.h"
#include "mini_test.h"

#include <set>

using namespace ds2::achievements;

namespace {
CatalogEntry Entry(uint32_t id, std::string label, std::string desc, std::string unachieved,
                   uint32_t gs) {
  CatalogEntry e;
  e.id = id;
  e.label = std::move(label);
  e.description = std::move(desc);
  e.unachieved_description = std::move(unachieved);
  e.gamerscore = gs;
  return e;
}
}  // namespace

TEST_CASE(empty_catalog_gives_no_lines) {
  const auto lines = BuildLines({}, [](uint32_t) { return true; }, [](uint32_t) { return uint64_t{1}; },
                                "untitled");
  CHECK(lines.empty());
  const Summary s = Summarize(lines);
  CHECK(s.total == 0 && s.unlocked == 0 && s.gamerscore_earned == 0);
}

TEST_CASE(locked_and_unlocked_lines_keep_catalog_order) {
  const std::vector<CatalogEntry> catalog = {
      Entry(1, "First", "Done it", "Do it first", 10),
      Entry(2, "Second", "Done too", "", 20),
      Entry(3, "Third", "Done three", "Hint three", 30),
  };
  const std::set<uint32_t> unlocked = {2};
  const auto lines = BuildLines(
      catalog, [&](uint32_t id) { return unlocked.count(id) > 0; },
      [](uint32_t id) { return uint64_t{1000 + id}; }, "untitled");
  CHECK(lines.size() == 3);
  CHECK(lines[0].id == 1 && lines[1].id == 2 && lines[2].id == 3);
  CHECK(!lines[0].unlocked && lines[1].unlocked && !lines[2].unlocked);
  CHECK(lines[1].unlock_time == 1002);
  CHECK(lines[0].unlock_time == 0);
  CHECK(lines[0].gamerscore == 10);
}

TEST_CASE(locked_shows_unachieved_text_or_falls_back_to_description) {
  const std::vector<CatalogEntry> catalog = {
      Entry(1, "A", "Real description", "Hint", 5),
      Entry(2, "B", "Only description", "", 5),
  };
  const auto lines = BuildLines(catalog, [](uint32_t) { return false; },
                                [](uint32_t) { return uint64_t{0}; }, "untitled");
  CHECK(lines[0].text == "Hint");
  CHECK(lines[1].text == "Only description");
}

TEST_CASE(unlocked_always_shows_the_real_description) {
  const std::vector<CatalogEntry> catalog = {Entry(1, "A", "Real description", "Hint", 5)};
  const auto lines = BuildLines(catalog, [](uint32_t) { return true; },
                                [](uint32_t) { return uint64_t{7}; }, "untitled");
  CHECK(lines[0].text == "Real description");
  CHECK(lines[0].unlock_time == 7);
}

TEST_CASE(empty_label_gets_the_untitled_text) {
  const std::vector<CatalogEntry> catalog = {Entry(9, "", "", "", 0)};
  const auto lines = BuildLines(catalog, [](uint32_t) { return false; },
                                [](uint32_t) { return uint64_t{0}; }, "Sem nome");
  CHECK(lines[0].label == "Sem nome");
  CHECK(lines[0].text.empty());  // Stays empty; the menu shows its localized note instead.
}

TEST_CASE(unlock_event_changes_the_next_build) {
  const std::vector<CatalogEntry> catalog = {Entry(1, "A", "D", "H", 5)};
  std::set<uint32_t> unlocked;
  auto build = [&] {
    return BuildLines(catalog, [&](uint32_t id) { return unlocked.count(id) > 0; },
                      [](uint32_t) { return uint64_t{42}; }, "u");
  };
  CHECK(!build()[0].unlocked);
  unlocked.insert(1);  // The runtime unlocked it; the menu rebuilds on its callback.
  CHECK(build()[0].unlocked);
  CHECK(build()[0].text == "D");
}

TEST_CASE(summary_counts_unlocked_and_gamerscore) {
  const std::vector<CatalogEntry> catalog = {
      Entry(1, "A", "", "", 10),
      Entry(2, "B", "", "", 20),
      Entry(3, "C", "", "", 30),
  };
  const std::set<uint32_t> unlocked = {1, 3};
  const auto lines = BuildLines(catalog, [&](uint32_t id) { return unlocked.count(id) > 0; },
                                [](uint32_t) { return uint64_t{1}; }, "u");
  const Summary s = Summarize(lines);
  CHECK(s.total == 3);
  CHECK(s.unlocked == 2);
  CHECK(s.gamerscore_earned == 40);
}
