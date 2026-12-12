// Settings the in-game menu owns (docs/PS5-SETTINGS.md): the menu's own language and the output
// volume. Volume and mute scale the shared output gain that every audio driver applies
// (rex::audio::SetOutputGain), so they act live without touching the drivers.

#include "ds2_settings_cvars.h"

#include <algorithm>
#include <string>
#include <string_view>

#include "ds2_settings_rows.h"

#include <rex/audio/downmix.h>
#include <rex/cvar.h>

REXCVAR_DEFINE_STRING(ds2_menu_language, "pt", "DS2", "Settings menu language: pt, en")
    .allowed({"pt", "en"})
    .lifecycle(rex::cvar::Lifecycle::kHotReload);
REXCVAR_DEFINE_INT32(ds2_audio_volume, 100, "DS2", "Output volume, 0-100")
    .range(0, 100)
    .lifecycle(rex::cvar::Lifecycle::kHotReload);
REXCVAR_DEFINE_BOOL(ds2_audio_mute, false, "DS2", "Mute audio output")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);
// Performance indicators (ds2_perf_hud.cpp).
// Settings popup effects (ds2_settings_menu.cpp). Config-file only, not rows.
// Frame trace capture (ds2_app.h). Config-file only: set `perf_trace = true` in ds2.toml.
REXCVAR_DEFINE_BOOL(perf_trace, false, "DS2", "Capture the per-frame performance trace")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);
REXCVAR_DEFINE_BOOL(ds2_menu_halo, true, "DS2", "Pulse the halo around the focused settings row")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);
REXCVAR_DEFINE_BOOL(ds2_menu_interference, true, "DS2",
                    "Show the horizontal interference in the settings popup")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);
REXCVAR_DEFINE_BOOL(ds2_hud_fps, false, "DS2", "Show the FPS indicator")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);
REXCVAR_DEFINE_BOOL(ds2_hud_cpu, false, "DS2", "Show the CPU usage indicator")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);
REXCVAR_DEFINE_BOOL(ds2_hud_memory, false, "DS2", "Show the memory usage indicator")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);
REXCVAR_DEFINE_BOOL(ds2_hud_gpu, false, "DS2", "Show the GPU usage indicator")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);
REXCVAR_DEFINE_STRING(ds2_hud_position, "top_right", "DS2",
                      "Indicator corner: top_right, top_left, bottom_right, bottom_left")
    .allowed({"top_right", "top_left", "bottom_right", "bottom_left"})
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

namespace ds2::settings {

void ApplyAudioGain() {
  const int volume = std::clamp(static_cast<int>(REXCVAR_GET(ds2_audio_volume)), 0, 100);
  rex::audio::SetOutputGain(REXCVAR_GET(ds2_audio_mute) ? 0.0f : volume / 100.0f);
}

void InstallAudioGain() {
  ApplyAudioGain();
  rex::cvar::RegisterChangeCallback("ds2_audio_volume",
                                    [](std::string_view, std::string_view) { ApplyAudioGain(); });
  rex::cvar::RegisterChangeCallback("ds2_audio_mute",
                                    [](std::string_view, std::string_view) { ApplyAudioGain(); });
}

RestoreReport RestoreDefaults() {
  RestoreReport report;
  for (const Row& row : Rows()) {
    const std::string name(row.cvar);
    if (name.empty() || name == "ds2_menu_language" || !rex::cvar::GetFlagInfo(name)) continue;
    const std::string before = rex::cvar::GetFlagByName(name);
    rex::cvar::ResetToDefault(name);
    if (rex::cvar::GetFlagByName(name) == before) continue;
    report.changed = true;
    report.restart = report.restart || row.restart;
    report.audio = report.audio || name.rfind("ds2_audio", 0) == 0;
  }
  return report;
}

HudSettings Hud() {
  return {REXCVAR_GET(ds2_hud_fps), REXCVAR_GET(ds2_hud_cpu), REXCVAR_GET(ds2_hud_memory),
          REXCVAR_GET(ds2_hud_gpu), REXCVAR_GET(ds2_hud_position)};
}

std::string MenuLanguage() {
  return REXCVAR_GET(ds2_menu_language);
}

bool MenuHaloEnabled() {
  return REXCVAR_GET(ds2_menu_halo);
}

bool MenuInterferenceEnabled() {
  return REXCVAR_GET(ds2_menu_interference);
}

}  // namespace ds2::settings
