#include "ds2_settings_rows.h"
#include "ds2_settings_strings.h"
#include "mini_test.h"

#include <optional>
#include <string>
#include <string_view>

using namespace ds2::settings;

namespace {
const Row& RowFor(std::string_view cvar) {
  for (const Row& r : Rows()) {
    if (r.cvar == cvar) return r;
  }
  static const Row kNone{};
  return kNone;
}
}  // namespace

TEST_CASE(sharpness_row_visibility) {
  const Row& fsr = RowFor("present_fsr_sharpness_reduction");
  const Row& cas = RowFor("present_cas_additional_sharpness");
  CHECK(RowVisible(fsr, "fsr"));
  CHECK(!RowVisible(fsr, "cas"));
  CHECK(!RowVisible(fsr, "bilinear"));
  CHECK(RowVisible(cas, "cas"));
  CHECK(!RowVisible(cas, "fsr"));
  CHECK(!RowVisible(cas, "bilinear"));
  CHECK(RowVisible(RowFor("present_effect"), "bilinear"));
}

TEST_CASE(list_steps_clamp) {
  const Row& up = RowFor("present_effect");
  CHECK(StepValue(up, "fsr", +1) == "fsr");
  CHECK(StepValue(up, "bilinear", -1) == "bilinear");
  CHECK(StepValue(up, "bilinear", +1) == "cas");
}

TEST_CASE(unknown_value_steps_to_first) {
  CHECK(StepValue(RowFor("resolution"), "1280x720", +1) == "720p");
  CHECK(StepValue(RowFor("resolution"), "", +1) == "720p");
}

TEST_CASE(numeric_list_matches_formatted_value) {
  const Row& fsr = RowFor("present_fsr_sharpness_reduction");
  CHECK(StepValue(fsr, "0.250000", +1) == "0.5");
  // Off-grid default (0.2) moves to the neighbouring grid value in the pressed direction.
  CHECK(StepValue(fsr, "0.2", +1) == "0.25");
  CHECK(StepValue(fsr, "0.2", -1) == "0");
  CHECK(StepValue(fsr, "2", +1) == "2");
}

TEST_CASE(int_range_clamps) {
  const Row& volume = RowFor("ds2_audio_volume");
  CHECK(StepValue(volume, "100", +1) == "100");
  CHECK(StepValue(volume, "0", -1) == "0");
  CHECK(StepValue(volume, "50", +1) == "55");
  CHECK(StepValue(RowFor("resolution_scale"), "3", +1) == "3");
}

TEST_CASE(bool_flips) {
  CHECK(StepValue(RowFor("vsync"), "true", +1) == "false");
  CHECK(StepValue(RowFor("vsync"), "false", -1) == "true");
}

TEST_CASE(language_rows) {
  const Row& lang = RowFor("user_language");
  CHECK(lang.choices.size() == 3);
  if (lang.choices.size() == 3) {
    CHECK(lang.choices[0].value == "1");
    CHECK(lang.choices[1].value == "4");
    CHECK(lang.choices[2].value == "5");
  }
  CHECK(lang.restart);
  CHECK(!RowFor("ds2_menu_language").restart);
}

TEST_CASE(strings_complete) {
  auto has = [](std::string_view id) {
    return !Text(id, "pt").empty() && Text(id, "pt") != id && !Text(id, "en").empty() &&
           Text(id, "en") != id;
  };
  for (const Row& r : Rows()) {
    CHECK(has(r.label_id));
    for (const Choice& c : r.choices) {
      if (!c.label_id.empty()) CHECK(has(c.label_id));
    }
  }
  for (std::string_view id : kUiStringIds) CHECK(has(id));
}

TEST_CASE(text_falls_back) {
  CHECK(Text("tab_graphics", "xx") == Text("tab_graphics", "en"));
  CHECK(Text("no_such_id", "pt") == "no_such_id");
}

TEST_CASE(rows_need_their_cvar) {
  auto all = [](std::string_view) { return true; };
  auto no_fidelityfx = [](std::string_view name) {
    return name != "present_fsr_sharpness_reduction" && name != "present_cas_additional_sharpness";
  };
  CHECK(RowAvailable(RowFor("present_effect"), all));
  // Without FidelityFX the presenter only allows bilinear: the upscaler row is useless.
  CHECK(!RowAvailable(RowFor("present_effect"), no_fidelityfx));
  CHECK(!RowAvailable(RowFor("present_fsr_sharpness_reduction"), no_fidelityfx));
  CHECK(RowAvailable(RowFor("resolution"), no_fidelityfx));
  // Action rows have no cvar and are always available.
  for (const Row& r : Rows()) {
    if (r.kind == Kind::kAction) CHECK(RowAvailable(r, no_fidelityfx));
  }
}

TEST_CASE(serialize_rows_writes_typed_toml) {
  auto get = [](std::string_view name) -> std::optional<std::string> {
    if (name == "resolution") return "1080p";
    if (name == "vsync") return "false";
    if (name == "ds2_audio_volume") return "55";
    if (name == "user_language") return "4";
    if (name == "present_fsr_sharpness_reduction") return "0.250000";
    if (name == "ds2_menu_language") return "en";
    return std::nullopt;  // not registered in this build
  };
  const std::string toml = SerializeRows(Rows(), get);
  CHECK(toml.find("resolution = \"1080p\"\n") != std::string::npos);
  CHECK(toml.find("vsync = false\n") != std::string::npos);
  CHECK(toml.find("ds2_audio_volume = 55\n") != std::string::npos);
  CHECK(toml.find("user_language = 4\n") != std::string::npos);
  CHECK(toml.find("present_fsr_sharpness_reduction = 0.250000\n") != std::string::npos);
  CHECK(toml.find("ds2_menu_language = \"en\"\n") != std::string::npos);
  CHECK(toml.find("present_effect") == std::string::npos);
  CHECK(toml.find("row_perf_overlay") == std::string::npos);
}

TEST_CASE(performance_tab_has_the_indicators) {
  for (std::string_view cvar : {"ds2_hud_fps", "ds2_hud_cpu", "ds2_hud_memory", "ds2_hud_gpu"}) {
    const Row& r = RowFor(cvar);
    CHECK(r.cvar == cvar);
    CHECK(r.tab == Tab::kPerformance);
    CHECK(r.kind == Kind::kBool);
    CHECK(!r.restart);
  }
  const Row& pos = RowFor("ds2_hud_position");
  CHECK(pos.tab == Tab::kPerformance);
  CHECK(!pos.restart);
  CHECK(StepValue(pos, "top_right", +1) == "top_left");
  CHECK(StepValue(pos, "bottom_left", +1) == "bottom_left");
  CHECK(std::string_view(TabId(Tab::kPerformance)) == "tab_performance");
  CHECK(kTabCount == 6);
}

TEST_CASE(achievements_tab_is_a_placeholder) {
  CHECK(std::string_view(TabId(Tab::kAchievements)) == "tab_achievements");
  for (const Row& r : Rows()) CHECK(r.tab != Tab::kAchievements);
  CHECK(Text("achievements_placeholder", "pt") != "achievements_placeholder");
}

TEST_CASE(frame_rate_row_offers_30_and_60) {
  const Row& fps = RowFor("ds2_frame_rate");
  CHECK(fps.tab == Tab::kGraphics);
  CHECK(fps.kind == Kind::kList);
  CHECK(!fps.restart);
  CHECK(fps.choices.size() == 2);
  CHECK(StepValue(fps, "30", +1) == "60");
  CHECK(StepValue(fps, "60", +1) == "60");
  CHECK(StepValue(fps, "60", -1) == "30");
}
