#pragma once
// Pure gamepad model for the in-game settings menu: turns XInput button bitmasks sampled over time
// into menu actions (open/close combo, edge-triggered navigation, D-pad auto-repeat) and moves a
// row cursor that skips hidden rows. No SDK or ImGui dependencies; unit-tested on the host by
// tests/cpp/ds2_menu_input_test.cpp.

#include <cstdint>
#include <span>
#include <vector>

namespace ds2::menu {

enum class Action { kToggle, kTabPrev, kTabNext, kUp, kDown, kLeft, kRight, kConfirm, kBack, kRestore };

// XInput gamepad button bits (the PS5 pad driver maps touchpad to BACK and Options to START).
inline constexpr uint16_t kBtnUp = 0x0001;
inline constexpr uint16_t kBtnDown = 0x0002;
inline constexpr uint16_t kBtnLeft = 0x0004;
inline constexpr uint16_t kBtnRight = 0x0008;
inline constexpr uint16_t kBtnStart = 0x0010;
inline constexpr uint16_t kBtnBack = 0x0020;
inline constexpr uint16_t kBtnLb = 0x0100;
inline constexpr uint16_t kBtnRb = 0x0200;
inline constexpr uint16_t kBtnA = 0x1000;
inline constexpr uint16_t kBtnB = 0x2000;
inline constexpr uint16_t kBtnY = 0x8000;

inline constexpr uint64_t kRepeatDelayMs = 400;
inline constexpr uint64_t kRepeatIntervalMs = 80;

class InputModel {
 public:
  // Samples the pad. Returns the actions triggered by this sample. While the menu is closed only
  // kToggle is ever returned.
  std::vector<Action> Tick(uint16_t buttons, uint64_t now_ms, bool menu_open) {
    std::vector<Action> out;
    const uint16_t pressed = static_cast<uint16_t>(buttons & ~previous_);
    constexpr uint16_t kCombo = kBtnBack | kBtnStart;

    if (combo_held_) {
      // Swallow everything until both combo buttons are released.
      if ((buttons & kCombo) == 0) {
        combo_held_ = false;
      }
      previous_ = buttons;
      repeat_button_ = 0;
      return out;
    }
    if ((buttons & kCombo) == kCombo && (pressed & kCombo) != 0) {
      combo_held_ = true;
      previous_ = buttons;
      repeat_button_ = 0;
      out.push_back(Action::kToggle);
      return out;
    }
    if (menu_open) {
      struct Map {
        uint16_t button;
        Action action;
      };
      static constexpr Map kEdges[] = {
          {kBtnLb, Action::kTabPrev}, {kBtnRb, Action::kTabNext}, {kBtnA, Action::kConfirm},
          {kBtnB, Action::kBack}, {kBtnY, Action::kRestore},
      };
      static constexpr Map kRepeating[] = {
          {kBtnUp, Action::kUp},
          {kBtnDown, Action::kDown},
          {kBtnLeft, Action::kLeft},
          {kBtnRight, Action::kRight},
      };
      for (const auto& m : kEdges) {
        if (pressed & m.button) out.push_back(m.action);
      }
      for (const auto& m : kRepeating) {
        if (pressed & m.button) {
          out.push_back(m.action);
          repeat_button_ = m.button;
          repeat_action_ = m.action;
          next_repeat_ms_ = now_ms + kRepeatDelayMs;
        }
      }
      if (repeat_button_ != 0) {
        if ((buttons & repeat_button_) == 0) {
          repeat_button_ = 0;
        } else if (!(pressed & repeat_button_) && now_ms >= next_repeat_ms_) {
          out.push_back(repeat_action_);
          next_repeat_ms_ += kRepeatIntervalMs;
          if (next_repeat_ms_ <= now_ms) next_repeat_ms_ = now_ms + kRepeatIntervalMs;
        }
      }
    } else {
      repeat_button_ = 0;
    }
    previous_ = buttons;
    return out;
  }

  // True from the combo press until both BACK and START are released. The game must not see
  // those buttons meanwhile.
  bool ComboHeld() const { return combo_held_; }

 private:
  uint16_t previous_ = 0;
  bool combo_held_ = false;
  uint16_t repeat_button_ = 0;
  Action repeat_action_ = Action::kDown;
  uint64_t next_repeat_ms_ = 0;
};

// Decides which buttons the game sees. Runs on the guest's pad reads, so its view is exactly what
// the game would get:
// - while the menu is open the game gets nothing;
// - buttons still held when the menu closes stay hidden until released (the ○ that closed it);
// - BACK + START together (the menu combo) are always hidden, and stay hidden until released.
class GuestGate {
 public:
  uint16_t Filter(uint16_t buttons, bool menu_open) {
    constexpr uint16_t kCombo = kBtnBack | kBtnStart;
    latched_ &= buttons;  // Released buttons reach the game again on their next press.
    if (menu_open) {
      latched_ |= buttons;
      return 0;
    }
    if ((buttons & kCombo) == kCombo) latched_ |= kCombo;
    return static_cast<uint16_t>(buttons & ~latched_);
  }

 private:
  uint16_t latched_ = 0;
};

struct RowRef {
  int tab;
  bool visible;
};

// Index of the first visible row of `tab`, or -1 when it has none.
inline int FirstVisibleRow(std::span<const RowRef> rows, int tab) {
  for (size_t i = 0; i < rows.size(); ++i) {
    if (rows[i].tab == tab && rows[i].visible) return static_cast<int>(i);
  }
  return -1;
}

// Next visible row of `tab` after `current` in direction `dir` (+1/-1), wrapping. Returns
// `current` if no other row is visible and -1 if the tab has no visible row.
inline int MoveRow(std::span<const RowRef> rows, int tab, int current, int dir) {
  if (FirstVisibleRow(rows, tab) < 0) return -1;
  const int n = static_cast<int>(rows.size());
  int i = current;
  for (int step = 0; step < n; ++step) {
    i = ((i + dir) % n + n) % n;
    if (rows[i].tab == tab && rows[i].visible) return i;
  }
  return current;
}

// The tab L1 (dir -1) or R1 (dir +1) moves to from `tab`, skipping tabs that are not available
// in this build, wrapping. Stays on `tab` when no other tab is available.
inline int StepTab(std::span<const bool> available, int tab, int dir) {
  const int n = static_cast<int>(available.size());
  if (n == 0) return tab;
  int i = tab;
  for (int step = 0; step < n; ++step) {
    i = ((i + dir) % n + n) % n;
    if (available[i]) return i;
  }
  return tab;
}

}  // namespace ds2::menu
