# PS5 in-game settings menu: design

Date: 2026-12-07. Branch: `ps5-settings-menu` (DS2) and `prospero-platform` (SDK fork).

## Intent

On the PS5 there is no keyboard and no mouse. Today the only in-game settings UI is ReXGlue's generic
`SettingsDialog` (F4): a mouse-driven list of every cvar, with a search box and a category tree. It is
unusable with a DualSense, and it looks like a debug tool.

We want a modern in-game menu, modeled on the Longshot Plus PS5 settings menu (`docs/ps5-settings.md`
in PS5_Longshot_Plus), adapted to DS2:

- opened and closed with **touchpad + Options**;
- tabs switched with **L1/R1**, rows selected with **D-pad ↑↓**, values changed with **←→**, and
  **✕** to confirm, **○** to go back or close;
- preferences saved automatically to `ds2.toml`, with options that only apply after a restart
  marked as such.

The look follows the official Dead Space 2 front-end:

- semi-transparent cyan holographic panels with thin chamfered frames;
- a slim condensed sans-serif font; the selected row is a brighter cyan bar with a ◄ marker;
- tabs in a header strip, and a footer with button prompts ("✕ Select ○ Back L1/R1 Tab").

The style is drawn by us. No EA art, fonts or textures go into the repository, and none are read from
the disc (the user chose this over reusing the real assets from the disc).

## Goals (v1)

| Tab | Rows (cvar) | Applies |
| --- | --- | --- |
| Graphics | Output resolution (`resolution`: 720p, 1080p, 1440p, 4k) | after restart |
| | Render scale (`resolution_scale`: 1x–3x) | after restart |
| | Upscaler (`present_effect`: Bilinear, CAS, FSR) | after restart |
| | Sharpness (`present_fsr_sharpness_reduction` or `present_cas_additional_sharpness`, follows the upscaler; hidden for Bilinear) | after restart |
| | VSync (`vsync`) | after restart |
| Audio | Volume (new `audio_volume`, 0–100 in steps of 5) | live |
| | Mute (`audio_mute`, newly defined for Prospero) | live |
| Gameplay | Game language (`user_language`: English 1, Français 4, Español 5, which are the languages on the disc) | after restart |
| | Menu language (new `ds2_menu_language`: Português, English) | live |
| Debug | Performance overlay (toggles ReXGlue's debug overlay) | live |
| | Log level (`log_level`: info, debug, trace) | after restart |

- Each change is written to the config file right away. On PS5 that is the user override
  `/data/ds2/ds2.toml`, which ReXApp already prefers over `/app0/ds2.toml`. On other platforms it is
  `config_path_`. `SaveConfig` writes every non-default value, including those that came from
  `/app0/ds2.toml`, so the override stays complete.
- Rows that apply after a restart show a "After restart" tag. When the menu closes with pending
  restart changes, a short notice says they take effect the next time the game starts.
- While the menu is open, the game receives no pad input.
- The menu is drawn on the existing ReXGlue ImGui overlay, so it costs nothing while closed.

## Non-goals (v1)

- **Frame generation and HDR.** Neither exists in the Xenos renderer; each would be its own large
  project.
- **Button remapping and vibration strength.** These are a second phase. The Controls tab is hidden
  until it has rows.
- **Mods tab, FOV and 60 FPS.** The PS5 build has `DS2_MODS=OFF`, and the mods were never tested on
  PS5. These come after the mod API is enabled and validated on the console.
- **"Restart now".** The menu only tells the player to restart.
- **Replacing ReXGlue's generic F4 `SettingsDialog`.** It stays as a developer tool on PC.

## Anti-goals

- Any EA asset, font or texture in the repo.
- Opening the menu triggering the game's own pause/back actions. The combo must be swallowed.
- A menu that only works with a mouse or keyboard.

## Approaches considered

1. **Restyle ReXGlue's generic `SettingsDialog` for gamepad (rejected).** It lists every cvar by raw
   name, which is the wrong surface for players. Theming it for DS2 inside the SDK would also tie a
   generic tool to one game.
2. **Port Longshot Plus `vk_menu.cpp` (rejected).** It is bound to Longshot's own Vulkan renderer,
   its `MkwVkHost` bridge and its INI format.
3. **New DS2 menu on the ReXGlue overlay, with generic plumbing in the SDK (chosen).**
   - The SDK gets small, reusable pieces: a raw gamepad read that bypasses input gating, an
     app-level input capture hook, Prospero audio volume and mute, a debug-overlay toggle, and a
     tested pure model for gamepad menu navigation.
   - DS2 gets the row table, the strings and the themed drawing.

## Design

### SDK fork (`rexglue-sdk-ps5`, branch `prospero-platform`)

- **`rex::input::InputSystem::GetRawState(user_index, X_INPUT_STATE*)`:** reads the first device
  without the active-callback gate. Buttons use the XInput mapping the drivers already produce
  (touchpad → BACK, Options → START), so the menu also works with PC controllers.
- **Input capture hook:**
  - `ReXApp` gains `virtual bool OnAppOverlayCapturesInput()`, default false;
  - the existing `SetActiveCallback` lambda returns false (game input off) when it is true.
- **`ReXApp::ToggleDebugOverlay()` / `IsDebugOverlayVisible()`:** public wrappers around the existing
  F3 logic.
- **Prospero audio:** `audio_volume` (int 0–100, default 100, hot reload) and `audio_mute` (bool,
  hot reload) are defined for Prospero. Samples are scaled in `ProsperoAudioSystem` before
  submission.
- **`rex::ui::GamepadMenuModel`** (pure, no ImGui), with Catch2 tests in `tests/unit/ui`:
  - combo edge detection: open or close fires once when BACK and START are both held, and then
    swallows both buttons until they are released;
  - edge-triggered navigation with auto-repeat on held D-pad (400 ms delay, then every 80 ms);
  - tab and row wraparound that skips hidden rows;
  - value stepping for list, bool, and int-range rows.

### DS2 (`src/app/`)

- **`ds2_settings_menu.h/.cpp`:**
  - an `ImGuiDialog` subclass created in `OnCreateDialogs` and present for the whole session;
  - each frame it polls `GetRawState(0)`, feeds `GamepadMenuModel`, and draws nothing while closed;
  - `OnAppOverlayCapturesInput()` returns whether it is open.
- **Row table:**
  - fields: tab, label key, cvar name, kind (list, bool or int range), values with label keys,
    restart flag, and visibility predicate;
  - writes go through `rex::cvar::SetFlagByName`, then `rex::cvar::SaveConfig(path)`;
  - on PS5 the path is `user_data_root / "ds2.toml"`.
- **Strings (`ds2_settings_strings.h`):** PT and EN tables keyed by label id, chosen by
  `ds2_menu_language`. The default is `pt`.
- **Theme:**
  - drawn with `ImDrawList`: chamfered panel path, outer glow (layered alpha strokes), faint
    scanlines, a header strip with tabs, a selection bar with a ◄ marker, and a footer with button
    prompts;
  - palette around `#0E2A36` panel at about 80% alpha, `#5FD3FF` lines and text, and `#BDF3FF`
    selected;
  - the font is a free condensed sans-serif (for example Roboto Condensed or Barlow Semi Condensed,
    OFL or Apache licensed), loaded in `OnConfigureFonts` with Latin-1 coverage for PT, FR and ES
    accents. It falls back to the ImGui default font if missing.
- **Docs:** add `docs/PS5-SETTINGS.md`, the user-facing text adapted from the Longshot Plus page
  (no Amiibo or microphone, saving to `ds2.toml`).

### Verification

- SDK Catch2 tests for `GamepadMenuModel` pass on the host build.
- The SDK and the DS2 PS5 build compile, link and sign.
- On the console:
  - the menu opens and closes with touchpad + Options, and the game does not react to the combo;
  - every row changes its value;
  - volume and mute act live;
  - `/data/ds2/ds2.toml` contains the changes;
  - after a restart, resolution, upscaler and language apply.

## Left to the builder

- Exact pixel metrics, glow layering and animation (a short fade or slide when opening).
- The specific font, if it is free and has Latin-1 coverage.
- Where the "After restart" tag sits within the row.
