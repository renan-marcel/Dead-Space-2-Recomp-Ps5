#pragma once
// Settings the in-game menu reads and writes (ds2_settings_cvars.cpp). The menu's row table names
// each setting with the 0.10 cvar name; this maps those names to the 0.14 settings registry.
// Settings owned by this program are declared in Ds2Settings (ds2_app.h).

#include <string>
#include <string_view>
#include <vector>

namespace ds2::settings {

// Registry lookup by the menu's key. Keys with no mapping are unknown.
bool Exists(std::string_view key);
// The value as text, empty when unknown.
std::string Value(std::string_view key);
// Sets the value at the file layer, so Save keeps it. False when unknown or refused.
bool SetText(std::string_view key, std::string_view text);

// The menu file: the path of the ds2 settings file the menu writes and loads.
std::string MenuFilePath();
// Loads the menu file at the file layer when it exists. Called once at startup.
void LoadMenu();
// Writes the file-layer values to the menu file. False on failure.
bool SaveMenu();

// What RestoreDefaults did. `unknown` lists the menu rows whose default is not known here.
struct RestoreReport {
  bool changed = false;
  bool restart = false;  // A changed row takes effect on the next start.
  bool audio = false;    // The audio gain must be applied again.
  std::vector<std::string> unknown;
};
// Sets every menu row to its default at the file layer, except the menu language (so the menu
// does not change language under the player). Does not save: call SaveMenu after.
RestoreReport RestoreDefaults();

// Applies the volume and mute settings to the audio output gain. Called at startup and after
// each menu change.
void ApplyAudioGain();

// The performance indicators' settings (ds2_hud_*).
struct HudSettings {
  bool fps = false;
  bool cpu = false;
  bool memory = false;
  bool gpu = false;
  std::string position;
};
HudSettings Hud();

// Current value of ds2_menu_language ("pt" or "en").
std::string MenuLanguage();

}  // namespace ds2::settings
