// Settings the in-game menu owns and reads (docs/PS5-SETTINGS.md). The menu's row table names
// each setting by its 0.10 cvar name; the table below maps those names to the 0.14 registry.
// The ds2.* settings are declared in Ds2Settings; the SDK's own settings are read where they live.
// The menu writes its values at the file layer, so the saved file keeps them across starts.

#include "ds2_settings_cvars.h"

#include "ds2_settings_rows.h"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <string_view>

#include <rex/logging/log_category.h>
#include <rex/setting.h>
#include <rex/settings_registry.h>

namespace ds2::settings {
namespace {

struct KeyMap {
  std::string_view key;
  std::string_view full_name;
};

// Row keys (the menu's cvar names) to the registry's full names.
constexpr KeyMap kKeys[] = {
    // The SDK's settings, as the 0.14 owners name them.
    {"resolution", "ui.resolution"},
    {"user_language", "kernel.user_language"},
    {"vsync", "gpu.vsync"},
    {"log_level", "log.level"},
    {"mnk_mode", "hid.mnk_mode"},
    {"custom_textures_dump", "gpu.xenos.custom_textures_dump"},
    {"custom_textures_dump_preview", "gpu.xenos.custom_textures_dump_preview"},
    {"custom_textures_replace", "gpu.xenos.custom_textures_replace"},
    {"custom_textures_memory_limit", "gpu.xenos.custom_textures_memory_limit"},
    {"custom_textures_max_size", "gpu.xenos.custom_textures_max_size"},
    {"custom_textures_diagnostics", "gpu.xenos.custom_textures_diagnostics"},
    // The program's own settings (Ds2Settings). The upscaler and render scale rows have no effect
    // in this build: the 0.14 presenter exposes no upscaler settings.
    {"resolution_scale", "ds2.resolution_scale"},
    {"present_effect", "ds2.present_effect"},
    {"present_fsr_sharpness_reduction", "ds2.present_fsr_sharpness"},
    {"present_cas_additional_sharpness", "ds2.present_cas_sharpness"},
    {"ds2_frame_rate", "ds2.frame_rate"},
    {"ds2_audio_volume", "ds2.audio_volume"},
    {"ds2_audio_mute", "ds2.audio_mute"},
    {"ds2_menu_language", "ds2.menu_language"},
    {"ds2_hud_fps", "ds2.hud_fps"},
    {"ds2_hud_cpu", "ds2.hud_cpu"},
    {"ds2_hud_memory", "ds2.hud_memory"},
    {"ds2_hud_gpu", "ds2.hud_gpu"},
    {"ds2_hud_position", "ds2.hud_position"},
};

std::string_view FullName(std::string_view key) {
  for (const KeyMap& k : kKeys) {
    if (k.key == key) return k.full_name;
  }
  return {};
}

rex::SettingBase* Find(std::string_view key) {
  const std::string_view full = FullName(key);
  if (full.empty()) return nullptr;
  auto found = REX_SETTINGS().Find(full);
  return found ? *found : nullptr;
}

}  // namespace

bool Exists(std::string_view key) {
  return Find(key) != nullptr;
}

std::string Value(std::string_view key) {
  rex::SettingBase* setting = Find(key);
  return setting ? setting->GetText() : std::string();
}

bool SetText(std::string_view key, std::string_view text) {
  const std::string_view full = FullName(key);
  if (full.empty()) return false;
  auto set = REX_SETTINGS().SetText(rex::SettingLayer::kFile, full, text);
  if (!set) {
    REXLOG_WARN("ds2: menu setting {} refused: {}", key, text);
    return false;
  }
  return true;
}

std::string MenuFilePath() {
  return Value("ds2.menu_file");
}

void LoadMenu() {
  const std::filesystem::path path = MenuFilePath();
  std::error_code ec;
  if (path.empty() || !std::filesystem::is_regular_file(path, ec)) return;
  if (auto loaded = REX_SETTINGS().Load(path, rex::SettingLayer::kFile); !loaded) {
    REXLOG_WARN("ds2: menu settings {} not loaded", path.string());
  }
}

bool SaveMenu() {
  const std::filesystem::path path = MenuFilePath();
  if (path.empty()) return false;
  auto saved = REX_SETTINGS().Save(path);
  if (!saved) {
    REXLOG_WARN("ds2: menu settings {} not saved", path.string());
    return false;
  }
  return true;
}

namespace {

// Defaults of the rows this program owns (ds2_app.h) and the texture cache budgets documented in
// docs/PS5-SETTINGS.md. The SDK rows (resolution, vsync, language, log, custom textures, frame
// generation) are not listed: their defaults live in the SDK, and RestoreDefaults reports them.
struct DefaultValue {
  std::string_view key;
  std::string_view value;
};
constexpr DefaultValue kDefaults[] = {
    {"ds2_audio_volume", "100"},
    {"ds2_audio_mute", "false"},
    {"ds2_frame_rate", "30"},
    {"resolution_scale", "1"},
    {"present_effect", "bilinear"},
    {"present_fsr_sharpness_reduction", "1"},
    {"present_cas_additional_sharpness", "0.5"},
    {"texture_cache_memory_limit_soft", "384"},
    {"texture_cache_memory_limit_hard", "768"},
    {"ds2_hud_fps", "false"},
    {"ds2_hud_cpu", "false"},
    {"ds2_hud_memory", "false"},
    {"ds2_hud_gpu", "false"},
    {"ds2_hud_position", "top_right"},
};

std::string_view DefaultFor(std::string_view key) {
  for (const DefaultValue& d : kDefaults) {
    if (d.key == key) return d.value;
  }
  return {};
}

}  // namespace

RestoreReport RestoreDefaults() {
  RestoreReport report;
  for (const Row& row : Rows()) {
    const std::string_view key = row.cvar;
    if (key.empty() || key == "ds2_menu_language" || !Exists(key)) continue;
    const std::string_view def = DefaultFor(key);
    if (def.empty()) {
      report.unknown.emplace_back(key);
      continue;
    }
    if (Value(key) == def) continue;
    if (!SetText(key, def)) {
      report.unknown.emplace_back(key);
      continue;
    }
    report.changed = true;
    report.restart = report.restart || row.restart;
    report.audio = report.audio || key.substr(0, 9) == "ds2_audio";
  }
  return report;
}

void ApplyAudioGain() {
  const int volume = std::clamp(std::atoi(Value("ds2_audio_volume").c_str()), 0, 100);
  const bool mute = Value("ds2_audio_mute") == "true";
  const double gain = mute ? 0.0 : volume / 100.0;
  (void)REX_SETTINGS().SetText(rex::SettingLayer::kRuntime, "apu.gain", std::to_string(gain));
  (void)REX_SETTINGS().SetText(rex::SettingLayer::kRuntime, "apu.mute", mute ? "true" : "false");
}

HudSettings Hud() {
  return {Value("ds2_hud_fps") == "true", Value("ds2_hud_cpu") == "true",
          Value("ds2_hud_memory") == "true", Value("ds2_hud_gpu") == "true",
          Value("ds2_hud_position")};
}

std::string MenuLanguage() {
  return Value("ds2_menu_language");
}

}  // namespace ds2::settings
