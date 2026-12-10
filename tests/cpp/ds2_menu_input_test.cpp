#include "ds2_menu_input.h"
#include "mini_test.h"

#include <vector>

using namespace ds2::menu;

namespace {
constexpr uint16_t kCombo = kBtnBack | kBtnStart;
}

TEST_CASE(combo_toggles_once) {
  InputModel m;
  CHECK((m.Tick(kCombo, 0, false) == std::vector<Action>{Action::kToggle}));
  CHECK(m.Tick(kCombo, 500, false).empty());
  CHECK(m.Tick(0, 600, false).empty());
  CHECK((m.Tick(kCombo, 700, false) == std::vector<Action>{Action::kToggle}));
}

TEST_CASE(combo_swallow_until_release) {
  InputModel m;
  m.Tick(kCombo, 0, false);
  CHECK(m.ComboHeld());
  CHECK(m.Tick(kBtnStart, 10, true).empty());
  CHECK(m.ComboHeld());
  CHECK(m.Tick(0, 20, true).empty());
  CHECK(!m.ComboHeld());
}

TEST_CASE(closed_menu_emits_only_toggle) {
  InputModel m;
  CHECK(m.Tick(kBtnA, 0, false).empty());
  CHECK(m.Tick(kBtnDown, 100, false).empty());
}

TEST_CASE(edge_actions) {
  const struct {
    uint16_t button;
    Action action;
  } cases[] = {
      {kBtnUp, Action::kUp},       {kBtnDown, Action::kDown},       {kBtnLeft, Action::kLeft},
      {kBtnRight, Action::kRight}, {kBtnLb, Action::kTabPrev},      {kBtnRb, Action::kTabNext},
      {kBtnA, Action::kConfirm},   {kBtnB, Action::kBack},         {kBtnY, Action::kRestore},
  };
  for (const auto& c : cases) {
    InputModel m;
    CHECK((m.Tick(c.button, 0, true) == std::vector<Action>{c.action}));
    CHECK(m.Tick(0, 10, true).empty());
  }
  // Non-repeating buttons fire once while held.
  InputModel m;
  m.Tick(kBtnA, 0, true);
  CHECK(m.Tick(kBtnA, 1000, true).empty());
}

TEST_CASE(dpad_repeat) {
  InputModel m;
  CHECK((m.Tick(kBtnDown, 0, true) == std::vector<Action>{Action::kDown}));
  CHECK(m.Tick(kBtnDown, 399, true).empty());
  CHECK((m.Tick(kBtnDown, 400, true) == std::vector<Action>{Action::kDown}));
  CHECK(m.Tick(kBtnDown, 479, true).empty());
  CHECK((m.Tick(kBtnDown, 480, true) == std::vector<Action>{Action::kDown}));
  CHECK((m.Tick(kBtnDown, 560, true) == std::vector<Action>{Action::kDown}));
}

TEST_CASE(cursor_skips_hidden_rows) {
  const RowRef rows[] = {{0, true}, {0, false}, {0, true}, {1, true}};
  CHECK(MoveRow(rows, 0, 0, +1) == 2);
  CHECK(MoveRow(rows, 0, 2, +1) == 0);
  CHECK(MoveRow(rows, 0, 0, -1) == 2);
  CHECK(FirstVisibleRow(rows, 1) == 3);
  CHECK(FirstVisibleRow(rows, 5) == -1);
  const RowRef single[] = {{0, true}, {0, false}};
  CHECK(MoveRow(single, 0, 0, +1) == 0);
  CHECK(MoveRow(single, 3, 0, +1) == -1);
}

TEST_CASE(gate_blocks_everything_while_open) {
  GuestGate g;
  CHECK(g.Filter(kBtnA | kBtnDown, true) == 0);
}

TEST_CASE(gate_passes_buttons_while_closed) {
  GuestGate g;
  CHECK(g.Filter(kBtnA | kBtnDown, false) == (kBtnA | kBtnDown));
}

TEST_CASE(gate_swallows_buttons_held_at_close_until_released) {
  GuestGate g;
  g.Filter(kBtnB, true);                     // ○ pressed to close the menu
  CHECK(g.Filter(kBtnB, false) == 0);        // still held after close: swallowed
  CHECK(g.Filter(kBtnB | kBtnA, false) == kBtnA);
  CHECK(g.Filter(0, false) == 0);            // released
  CHECK(g.Filter(kBtnB, false) == kBtnB);    // a new press reaches the game
}

TEST_CASE(gate_strips_combo_and_latches_both) {
  GuestGate g;
  CHECK(g.Filter(kBtnBack | kBtnStart | kBtnA, false) == kBtnA);
  CHECK(g.Filter(kBtnStart, false) == 0);    // touchpad released first: START still swallowed
  CHECK(g.Filter(0, false) == 0);
  CHECK(g.Filter(kBtnStart, false) == kBtnStart);
}

// L1/R1 skip tabs the build hides (the Textures tab without the SDK's custom texture cvars).
TEST_CASE(tab_step_skips_hidden_tabs) {
  const bool all[] = {true, true, true, true, true, true, true};
  CHECK(StepTab(all, 0, +1) == 1);
  CHECK(StepTab(all, 6, +1) == 0);
  CHECK(StepTab(all, 0, -1) == 6);

  const bool no_textures[] = {true, true, true, true, true, false, true};
  CHECK(StepTab(no_textures, 4, +1) == 6);
  CHECK(StepTab(no_textures, 6, -1) == 4);
  CHECK(StepTab(no_textures, 6, +1) == 0);

  // Only one tab available: stay on it.
  const bool one[] = {false, false, true, false};
  CHECK(StepTab(one, 2, +1) == 2);
  CHECK(StepTab(one, 2, -1) == 2);
  // Starting on a hidden tab moves to the next available one.
  CHECK(StepTab(one, 0, +1) == 2);
}
