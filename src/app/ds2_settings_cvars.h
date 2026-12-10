#pragma once
// Settings owned by the in-game menu (ds2_settings_cvars.cpp).

#include <string>

namespace ds2::settings {

// Applies ds2_audio_volume / ds2_audio_mute to the output gain.
void ApplyAudioGain();
// Applies the gain now and on every later change of either cvar.
void InstallAudioGain();
// The performance indicators' settings (ds2_hud_*).
struct HudSettings {
  bool fps = false;
  bool cpu = false;
  bool memory = false;
  bool gpu = false;
  std::string position;
};
HudSettings Hud();
inline constexpr const char* kHudCvars[] = {"ds2_hud_fps", "ds2_hud_cpu", "ds2_hud_memory",
                                            "ds2_hud_gpu", "ds2_hud_position"};

// Current value of ds2_menu_language ("pt" or "en").
std::string MenuLanguage();

// What RestoreDefaults changed. `restart` and `audio` tell the caller what to apply again.
struct RestoreReport {
  bool changed = false;
  bool restart = false;
  bool audio = false;
};
// Sets every menu row to its registered default, except the menu language so the menu does not
// change language under the player. Does not save.
RestoreReport RestoreDefaults();

}  // namespace ds2::settings
