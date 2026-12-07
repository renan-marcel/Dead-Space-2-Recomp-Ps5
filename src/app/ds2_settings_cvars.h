#pragma once
// Settings owned by the in-game menu (ds2_settings_cvars.cpp).

#include <string>

namespace ds2::settings {

// Applies ds2_audio_volume / ds2_audio_mute to the output gain.
void ApplyAudioGain();
// Applies the gain now and on every later change of either cvar.
void InstallAudioGain();
// Current value of ds2_menu_language ("pt" or "en").
std::string MenuLanguage();

}  // namespace ds2::settings
