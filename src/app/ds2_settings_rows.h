#pragma once
// The settings menu's row table and the pure helpers that step values. Rows name the cvar they
// edit; values are the cvar's string form. No SDK or ImGui dependencies; unit-tested on the host
// by tests/cpp/ds2_settings_rows_test.cpp.

#include <charconv>
#include <cmath>
#include <cstdlib>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace ds2::settings {

// kAchievements has no rows yet: the menu shows a placeholder there. kTextures needs the SDK's
// custom texture cvars and is hidden without them (see TabAvailable).
enum class Tab { kGraphics, kAudio, kGameplay, kAchievements, kPerformance, kTextures, kDebug };
inline constexpr int kTabCount = 7;

// String id of a tab's name.
constexpr std::string_view TabId(Tab tab) {
  constexpr std::string_view kIds[kTabCount] = {"tab_graphics",    "tab_audio",
                                                "tab_gameplay",    "tab_achievements",
                                                "tab_performance", "tab_textures",
                                                "tab_debug"};
  return kIds[static_cast<int>(tab)];
}

enum class Kind { kList, kBool, kIntRange, kAction };

struct Choice {
  std::string_view value;
  std::string_view label_id;  // Empty: show the value itself (e.g. "1080p").
};

struct Row {
  Tab tab = Tab::kGraphics;
  std::string_view label_id;
  std::string_view cvar;  // Empty for kAction rows.
  Kind kind = Kind::kList;
  std::span<const Choice> choices;
  int lo = 0, hi = 0, step = 1;  // kIntRange only.
  bool restart = false;          // Takes effect on the next start.
};

namespace detail {

inline constexpr Choice kResolutions[] = {
    {"720p", ""}, {"1080p", ""}, {"1440p", ""}, {"4k", ""}};
inline constexpr Choice kUpscalers[] = {
    {"bilinear", "up_bilinear"}, {"cas", "up_cas"}, {"fsr", "up_fsr"}};
inline constexpr Choice kFsrSharpness[] = {{"0", ""},    {"0.25", ""}, {"0.5", ""},
                                           {"0.75", ""}, {"1", ""},    {"1.25", ""},
                                           {"1.5", ""},  {"1.75", ""}, {"2", ""}};
inline constexpr Choice kCasSharpness[] = {{"0", ""},   {"0.1", ""}, {"0.2", ""}, {"0.3", ""},
                                           {"0.4", ""}, {"0.5", ""}, {"0.6", ""}, {"0.7", ""},
                                           {"0.8", ""}, {"0.9", ""}, {"1", ""}};
inline constexpr Choice kFrameRates[] = {{"30", "fps_30"}, {"60", "fps_60"}};
inline constexpr Choice kGameLanguages[] = {{"1", "lang_en"}, {"4", "lang_fr"}, {"5", "lang_es"}};
inline constexpr Choice kMenuLanguages[] = {{"pt", "menu_pt"}, {"en", "menu_en"}};
inline constexpr Choice kHudPositions[] = {{"top_right", "pos_top_right"},
                                           {"top_left", "pos_top_left"},
                                           {"bottom_right", "pos_bottom_right"},
                                           {"bottom_left", "pos_bottom_left"}};
// Custom textures (experimental): the replacement memory budget in MB and the largest size.
inline constexpr Choice kTextureMemory[] = {{"256", "ct_mem_256"},
                                            {"512", "ct_mem_512"},
                                            {"1024", "ct_mem_1024"},
                                            {"2048", "ct_mem_2048"}};
inline constexpr Choice kTextureSizes[] = {{"2048", ""}, {"4096", ""}, {"8192", ""}};
// The GPU texture cache budgets in MB (restart). Every soft choice is at most the smallest hard
// choice, so any pair of the two rows is valid.
inline constexpr Choice kCacheSoft[] = {{"256", ""}, {"384", ""}, {"512", ""}, {"768", ""},
                                        {"1024", ""}};
inline constexpr Choice kCacheHard[] = {{"1024", ""}, {"1536", ""}, {"2048", ""}};
inline constexpr Choice kLogLevels[] = {
    {"info", "log_info"}, {"debug", "log_debug"}, {"trace", "log_trace"}};

inline constexpr Row kRows[] = {
    {Tab::kGraphics, "row_resolution", "resolution", Kind::kList, kResolutions, 0, 0, 1, true},
    {Tab::kGraphics, "row_render_scale", "resolution_scale", Kind::kIntRange, {}, 1, 3, 1, true},
    {Tab::kGraphics, "row_upscaler", "present_effect", Kind::kList, kUpscalers, 0, 0, 1, true},
    {Tab::kGraphics, "row_sharpness_fsr", "present_fsr_sharpness_reduction", Kind::kList,
     kFsrSharpness, 0, 0, 1, true},
    {Tab::kGraphics, "row_sharpness_cas", "present_cas_additional_sharpness", Kind::kList,
     kCasSharpness, 0, 0, 1, true},
    {Tab::kGraphics, "row_frame_rate", "ds2_frame_rate", Kind::kList, kFrameRates, 0, 0, 1, false},
    // Live: the presenter reads it with each frame (Vulkan only; adds one frame of latency).
    {Tab::kGraphics, "row_frame_generation", "present_frame_generation", Kind::kBool, {}, 0, 0, 1,
     false},
    {Tab::kGraphics, "row_vsync", "vsync", Kind::kBool, {}, 0, 0, 1, true},
    // The PS5 has spare memory: a larger texture cache keeps textures resident instead of
    // reloading them (more RAM, fewer stutters).
    {Tab::kGraphics, "row_tc_soft", "texture_cache_memory_limit_soft", Kind::kList, kCacheSoft, 0,
     0, 1, true},
    {Tab::kGraphics, "row_tc_hard", "texture_cache_memory_limit_hard", Kind::kList, kCacheHard, 0,
     0, 1, true},
    {Tab::kAudio, "row_volume", "ds2_audio_volume", Kind::kIntRange, {}, 0, 100, 5, false},
    {Tab::kAudio, "row_mute", "ds2_audio_mute", Kind::kBool, {}, 0, 0, 1, false},
    {Tab::kGameplay, "row_game_language", "user_language", Kind::kList, kGameLanguages, 0, 0, 1,
     true},
    {Tab::kGameplay, "row_menu_language", "ds2_menu_language", Kind::kList, kMenuLanguages, 0, 0,
     1, false},
    {Tab::kPerformance, "row_hud_fps", "ds2_hud_fps", Kind::kBool, {}, 0, 0, 1, false},
    {Tab::kPerformance, "row_hud_cpu", "ds2_hud_cpu", Kind::kBool, {}, 0, 0, 1, false},
    {Tab::kPerformance, "row_hud_memory", "ds2_hud_memory", Kind::kBool, {}, 0, 0, 1, false},
    {Tab::kPerformance, "row_hud_gpu", "ds2_hud_gpu", Kind::kBool, {}, 0, 0, 1, false},
    {Tab::kPerformance, "row_hud_position", "ds2_hud_position", Kind::kList, kHudPositions, 0, 0,
     1, false},
    // The dump and pack folders are not rows: they are edited in ds2.toml.
    {Tab::kTextures, "row_ct_dump", "custom_textures_dump", Kind::kBool, {}, 0, 0, 1, true},
    {Tab::kTextures, "row_ct_dump_preview", "custom_textures_dump_preview", Kind::kBool, {}, 0, 0,
     1, true},
    {Tab::kTextures, "row_ct_replace", "custom_textures_replace", Kind::kBool, {}, 0, 0, 1, true},
    {Tab::kTextures, "row_ct_memory", "custom_textures_memory_limit", Kind::kList, kTextureMemory,
     0, 0, 1, true},
    {Tab::kTextures, "row_ct_max_size", "custom_textures_max_size", Kind::kList, kTextureSizes, 0,
     0, 1, true},
    {Tab::kTextures, "row_ct_diagnostics", "custom_textures_diagnostics", Kind::kBool, {}, 0, 0, 1,
     false},
    {Tab::kDebug, "row_perf_overlay", "", Kind::kAction, {}, 0, 0, 1, false},
    {Tab::kDebug, "row_log_level", "log_level", Kind::kList, kLogLevels, 0, 0, 1, true},
};

inline bool ParseNumber(std::string_view s, double& out) {
  if (s.empty()) return false;
  std::string tmp(s);
  char* end = nullptr;
  out = std::strtod(tmp.c_str(), &end);
  return end && *end == '\0';
}

inline int ParseInt(std::string_view s, int fallback) {
  int v = fallback;
  auto [p, ec] = std::from_chars(s.data(), s.data() + s.size(), v);
  (void)p;
  return ec == std::errc() ? v : fallback;
}

}  // namespace detail

inline std::span<const Row> Rows() {
  return detail::kRows;
}

// Sharpness rows only make sense for the upscaler they tune.
inline bool RowVisible(const Row& row, std::string_view upscaler_value) {
  if (row.cvar == "present_fsr_sharpness_reduction") return upscaler_value == "fsr";
  if (row.cvar == "present_cas_additional_sharpness") return upscaler_value == "cas";
  return true;
}

// Whether this build can honour the row. `cvar_exists(name)` reports whether a cvar is registered.
// The upscaler row needs the FidelityFX presenter effects, whose sharpness cvars only exist when
// the SDK is built with FidelityFX (otherwise present_effect only allows "bilinear").
template <typename CvarExists>
bool RowAvailable(const Row& row, CvarExists&& cvar_exists) {
  if (row.cvar.empty()) return true;
  if (row.cvar == "present_effect") return cvar_exists("present_fsr_sharpness_reduction");
  return cvar_exists(row.cvar);
}

// Whether a tab belongs in the menu of this build: it has at least one available row, or it has
// no rows by design (the Achievements placeholder). The Textures tab disappears when the SDK has
// no custom texture cvars, as in the PC build.
template <typename CvarExists>
bool TabAvailable(Tab tab, CvarExists&& cvar_exists) {
  bool has_rows = false;
  for (const Row& row : Rows()) {
    if (row.tab != tab) continue;
    has_rows = true;
    if (RowAvailable(row, cvar_exists)) return true;
  }
  return !has_rows;
}

// The menu's own settings as TOML, one `name = value` line per row whose cvar is registered
// (`get(name)` returns nullopt otherwise). Bools and numbers are bare; other values are quoted.
// Written to the user override, which is loaded on top of the title's ds2.toml.
template <typename Getter>
std::string SerializeRows(std::span<const Row> rows, Getter&& get) {
  std::string out;
  for (const Row& row : rows) {
    if (row.cvar.empty()) continue;
    std::optional<std::string> value = get(row.cvar);
    if (!value) continue;
    double number = 0;
    const bool bare = row.kind == Kind::kBool || row.kind == Kind::kIntRange ||
                      detail::ParseNumber(*value, number);
    out += row.cvar;
    out += bare ? " = " + *value : " = \"" + *value + "\"";
    out += '\n';
  }
  return out;
}

// Index of `current` in a list row, or -1. Numeric lists also match formatted numbers
// ("0.250000" matches "0.25").
inline int ChoiceIndex(const Row& row, std::string_view current) {
  for (size_t i = 0; i < row.choices.size(); ++i) {
    if (row.choices[i].value == current) return static_cast<int>(i);
  }
  double cur = 0;
  if (!detail::ParseNumber(current, cur)) return -1;
  for (size_t i = 0; i < row.choices.size(); ++i) {
    double v = 0;
    if (detail::ParseNumber(row.choices[i].value, v) && std::abs(v - cur) < 1e-6) {
      return static_cast<int>(i);
    }
  }
  return -1;
}

// The value one step from `current` in direction `dir` (+1/-1). Lists clamp at their ends; an
// off-grid number moves to the neighbouring grid value; anything else unknown goes to the first
// choice. Bools flip; int ranges add dir*step and clamp to [lo, hi].
inline std::string StepValue(const Row& row, std::string_view current, int dir) {
  switch (row.kind) {
    case Kind::kBool:
      return current == "true" ? "false" : "true";
    case Kind::kIntRange: {
      int v = detail::ParseInt(current, row.lo) + dir * row.step;
      if (v < row.lo) v = row.lo;
      if (v > row.hi) v = row.hi;
      return std::to_string(v);
    }
    case Kind::kList: {
      if (row.choices.empty()) return std::string(current);
      const int n = static_cast<int>(row.choices.size());
      int i = ChoiceIndex(row, current);
      if (i < 0) {
        double cur = 0;
        if (detail::ParseNumber(current, cur)) {
          int pick = dir > 0 ? n - 1 : 0;
          for (int k = 0; k < n; ++k) {
            const int j = dir > 0 ? k : n - 1 - k;
            double v = 0;
            if (!detail::ParseNumber(row.choices[j].value, v)) continue;
            if ((dir > 0 && v > cur) || (dir < 0 && v < cur)) {
              pick = j;
              break;
            }
          }
          return std::string(row.choices[pick].value);
        }
        return std::string(row.choices[0].value);
      }
      i += dir;
      if (i < 0) i = 0;
      if (i >= n) i = n - 1;
      return std::string(row.choices[i].value);
    }
    case Kind::kAction:
      break;
  }
  return std::string(current);
}

}  // namespace ds2::settings
