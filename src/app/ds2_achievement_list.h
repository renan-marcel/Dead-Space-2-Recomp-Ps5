#pragma once
// Pure model of the settings popup's Achievements list: the game's own achievements (XAM/ReXGlue
// catalog), with each entry's unlock state. No SDK or ImGui types here, so host tests can check it
// (tests/cpp). The menu fills CatalogEntry from rex::system::AchievementManager and draws the lines.

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace ds2::achievements {

// One achievement as the runtime's catalog reports it (XDBF text in the game's language).
struct CatalogEntry {
  uint32_t id = 0;
  std::string label;
  std::string description;
  std::string unachieved_description;  // Shown while locked, when the title provides one.
  uint32_t gamerscore = 0;
};

// One list line, ready to draw. `text` is what the player reads under the name.
struct Line {
  uint32_t id = 0;
  std::string label;
  std::string text;
  uint32_t gamerscore = 0;
  bool unlocked = false;
  uint64_t unlock_time = 0;  // FILETIME, 0 while locked.
};

// Builds the list in catalog order. `untitled` replaces an empty name, so no line is blank.
// Unlocked entries show their description. Locked entries show the title's unachieved text when
// it has one, and the description otherwise. Empty text stays empty; the menu localizes that.
inline std::vector<Line> BuildLines(const std::vector<CatalogEntry>& catalog,
                                    const std::function<bool(uint32_t)>& is_unlocked,
                                    const std::function<uint64_t(uint32_t)>& unlock_time,
                                    const std::string& untitled) {
  std::vector<Line> lines;
  lines.reserve(catalog.size());
  for (const CatalogEntry& e : catalog) {
    Line line;
    line.id = e.id;
    line.label = e.label.empty() ? untitled : e.label;
    line.gamerscore = e.gamerscore;
    line.unlocked = is_unlocked(e.id);
    line.unlock_time = line.unlocked ? unlock_time(e.id) : 0;
    if (line.unlocked || e.unachieved_description.empty()) {
      line.text = e.description;
    } else {
      line.text = e.unachieved_description;
    }
    lines.push_back(std::move(line));
  }
  return lines;
}

// Number of unlocked lines and the total gamerscore earned, for a summary line.
struct Summary {
  uint32_t unlocked = 0;
  uint32_t total = 0;
  uint32_t gamerscore_earned = 0;
};

inline Summary Summarize(const std::vector<Line>& lines) {
  Summary s;
  s.total = static_cast<uint32_t>(lines.size());
  for (const Line& l : lines) {
    if (!l.unlocked) continue;
    ++s.unlocked;
    s.gamerscore_earned += l.gamerscore;
  }
  return s;
}

}  // namespace ds2::achievements
