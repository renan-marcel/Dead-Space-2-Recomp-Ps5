#include "ds2_settings_rows.h"
#include "ds2_settings_strings.h"
#include "mini_test.h"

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
