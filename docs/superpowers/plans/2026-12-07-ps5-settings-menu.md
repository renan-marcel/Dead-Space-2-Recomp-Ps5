# PS5 In-Game Settings Menu Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** A DualSense-driven, Dead Space 2-styled settings menu on the PS5, opened with touchpad + Options and saving to `ds2.toml`.

**Architecture:**
- The SDK fork gains a filtered and an unfiltered pad read on `InputSystem`, plus a public debug-overlay toggle on `ReXApp`.
- DS2 holds the rest:
  - a pure input and cursor model, header-only and unit-tested with g++;
  - a row table and PT/EN strings;
  - an `ImGuiDialog` that only exists while the menu is open;
  - a 60 Hz poller thread that opens the menu and feeds it actions.
- Game input is suppressed by the state filter.

**Tech Stack:** C++23, ReXGlue (cvar, ImGui overlay, InputSystem), Dear ImGui `ImDrawList`, Prospero toolchain in WSL Debian.

**Spec:** `docs/superpowers/specs/2026-12-07-ps5-settings-menu-design.md`

## Global Constraints

- No EA art, fonts or textures in the repo. The font is ImGui's bundled `Roboto-Medium.ttf` (Apache 2.0), embedded at build time with its license.
- Open/close: BACK (touchpad) + START (Options) held together. Tabs: LEFT_SHOULDER/RIGHT_SHOULDER. Rows: DPAD up/down. Values: DPAD left/right. A = confirm, B = back/close.
- D-pad auto-repeat: 400 ms initial delay, then every 80 ms.
- Palette:
  - panel `#0E2A36` at about 80% alpha;
  - lines and text `#5FD3FF`;
  - selected row `#BDF3FF`.
- Save path: PS5 `user_data_root / "ds2.toml"`; other platforms `config_path()`.
- Game languages: English 1, Français 4, Español 5. Menu languages: `pt` (default), `en`.
- **Deviations from the spec:**
  - Volume and mute become the DS2 cvars `ds2_audio_volume` (0–100, step 5, default 100) and `ds2_audio_mute` (default false), applied through the existing `rex::audio::SetOutputGain(float)`. The Prospero driver already multiplies by `GetOutputGain()`, and the PC build already defines `audio_mute` in the SDL driver, so the DS2 names avoid a duplicate.
  - The gamepad model lives in DS2, not the SDK. It is DS2-only today, and the SDK has no host test build here.
- **Out of scope** (see the spec non-goals): Controls tab, Mods tab, FOV, 60 FPS, frame generation, HDR, "restart now".

## Review Focus

1. **Options pressed slightly before the touchpad.** The game may see START for one poll and open its pause menu. This is accepted, and it is documented in `docs/PS5-SETTINGS.md`. When BACK and START are held together, both bits must be stripped (covered in Task 2).
2. **Buttons held across open and close.** The ✕ press that closes a notice, or the combo itself, must not reach the game or fire a second action (Task 2 test `combo_swallow_until_release`).
3. **Hidden rows.** Sharpness is hidden for Bilinear. Navigation must skip it, and the cursor must not sit on it after the upscaler changes (Task 2 test `cursor_skips_hidden_rows`, Task 3 test `sharpness_row_visibility`).
4. **A cvar value not in the row's list** (for example `resolution = "1280x720"` hand-written in `ds2.toml`). The row shows the raw value, and → moves to the first list entry without crashing (Task 3 test `unknown_value_steps_to_first`).
5. **Saving with `/data/ds2/ds2.toml` absent.** The first save creates it with every non-default value, including those loaded from `/app0/ds2.toml` (verified on the console in Task 5).

---

### Task 1: SDK input read paths and debug-overlay toggle

**Files:**
- Modify: `rexglue-sdk-ps5/include/rex/input/input_system.h`, `rexglue-sdk-ps5/src/input/input_system.cpp`
- Modify: `rexglue-sdk-ps5/include/rex/rex_app.h`, `rexglue-sdk-ps5/src/ui/rex_app.cpp`
- Modify (DS2): `sdk/rexglue_ps5.patch`

**Interfaces:**
- Produces:
  - `void rex::input::InputSystem::SetStateFilter(std::function<void(uint32_t user_index, X_INPUT_STATE& state)> filter);`
    It is applied at the end of `GetState`, only when the result is `X_ERROR_SUCCESS`.
  - `X_RESULT rex::input::InputSystem::GetUnfilteredState(uint32_t user_index, X_INPUT_STATE* out_state);`
    Same as `GetState`, without the filter.
  - `void rex::ReXApp::ToggleDebugOverlay();` and `bool rex::ReXApp::IsDebugOverlayVisible() const;`
    They move the existing F3 lambda body into the method, and the bind calls the method.
  - `InputSystem` gains a `std::mutex state_mutex_` held for the whole of `GetState` and `GetUnfilteredState`, so the menu poller and the guest thread never run `RefreshDevices` at the same time.

- [ ] **Step 1:** Implement the above. `GetState` and `GetUnfilteredState` share one private `GetStateLocked(user_index, out)`.
- [ ] **Step 2:** Build the SDK in WSL: `cmake --build ~/build-rexglue-ps5 -j 12 && cmake --install ~/build-rexglue-ps5`. Expected: exit 0, no `error:`.
- [ ] **Step 3:** Commit in the SDK (`Add filtered and unfiltered pad reads and a debug-overlay toggle`). Regenerate `sdk/rexglue_ps5.patch` with `git diff ds2-base prospero-platform` and commit it in DS2.

### Task 2: Pure gamepad menu model (DS2)

**Files:**
- Create: `src/app/ds2_menu_input.h` (header-only, depends only on `<cstdint>`, `<vector>` and `<span>`)
- Create: `tests/cpp/ds2_menu_input_test.cpp` (plain `assert`, own `main`)
- Create: `tools/run_cpp_tests.sh`: `g++ -std=c++23 -I src/app tests/cpp/*.cpp -o build-temp/cpp_tests && build-temp/cpp_tests`

**Interfaces:**
- Produces:
  - `namespace ds2::menu`
  - `enum class Action { kToggle, kTabPrev, kTabNext, kUp, kDown, kLeft, kRight, kConfirm, kBack };`
  - XInput bit constants for the bits the menu uses: `kBtnUp = 0x0001`, `kBtnDown = 0x0002`, `kBtnLeft = 0x0004`, `kBtnRight = 0x0008`, `kBtnStart = 0x0010`, `kBtnBack = 0x0020`, `kBtnLb = 0x0100`, `kBtnRb = 0x0200`, `kBtnA = 0x1000`, `kBtnB = 0x2000`.
  - `class InputModel`:
    - `std::vector<Action> Tick(uint16_t buttons, uint64_t now_ms, bool menu_open);`
    - `bool ComboHeld() const;` true from the combo press until both BACK and START are released.
  - `struct RowRef { int tab; bool visible; };`
  - `int MoveRow(std::span<const RowRef> rows, int tab, int current, int dir);` returns the next visible row index in `tab`, wrapping. It returns `current` if no other row is visible, and `-1` if the tab has none.
  - `int FirstVisibleRow(std::span<const RowRef> rows, int tab);`

- [ ] **Step 1: Write the failing tests**
  - `combo_toggles_once`:
    - `Tick(kBtnBack|kBtnStart, 0, false)` → `{kToggle}`;
    - the same buttons at t=500 → `{}`;
    - release, then press again → `{kToggle}`.
  - `combo_swallow_until_release`:
    - after the toggle, `ComboHeld()` is true while either button is held;
    - `Tick(kBtnStart, 10, true)` emits no action;
    - after `Tick(0, 20, true)`, `ComboHeld()` is false.
  - `closed_menu_emits_only_toggle`: `Tick(kBtnA, 0, false)` → `{}`.
  - `edge_actions`: with the menu open, each of DPAD, LB, RB, A and B pressed once emits exactly its action once.
  - `dpad_repeat`:
    - DOWN held from t=0 → `kDown` at t=0;
    - nothing at t=399;
    - `kDown` at t=400, t=480 and t=560.
  - `cursor_skips_hidden_rows`: with rows `{0,true},{0,false},{0,true},{1,true}`:
    - `MoveRow(rows, 0, 0, +1)` == 2;
    - `MoveRow(rows, 0, 2, +1)` == 0;
    - `MoveRow(rows, 0, 0, -1)` == 2;
    - `FirstVisibleRow(rows, 1)` == 3;
    - `FirstVisibleRow(rows, 5)` == -1.
- [ ] **Step 2:** In WSL, run `bash tools/run_cpp_tests.sh`. Expected: compile error (header missing).
- [ ] **Step 3:** Implement `ds2_menu_input.h`. Keep the per-button pressed state and next-repeat time. Only up, down, left and right repeat.
- [ ] **Step 4:** Run the tests. Expected: `all menu input tests passed`, exit 0.
- [ ] **Step 5:** Commit (`Add tested gamepad model for the settings menu`).

### Task 3: Rows, strings, and DS2 settings cvars

**Files:**
- Create: `src/app/ds2_settings_rows.h`, which holds the row table and the pure helpers. It uses no cvar or ImGui.
- Create: `src/app/ds2_settings_strings.h`, with PT and EN tables
- Create: `src/app/ds2_settings_cvars.cpp`, which holds `REXCVAR_DEFINE_STRING(ds2_menu_language, "pt", "DS2", ...)` with allowed values `pt` and `en`, plus `ds2_audio_volume` (INT32, range 0–100) and `ds2_audio_mute` (BOOL), all hot reload. It also holds `void ds2::settings::ApplyAudioGain();`, which calls `rex::audio::SetOutputGain(mute ? 0.f : volume / 100.f)`.
- Modify: the DS2 target sources in `CMakeLists.txt` (add the new .cpp)
- Test: `tests/cpp/ds2_settings_rows_test.cpp`

**Interfaces:**
- Consumes: `ds2::menu::RowRef` (Task 2)
- Produces:
  - `namespace ds2::settings`
  - `enum class Tab { kGraphics, kAudio, kGameplay, kDebug };`
  - `enum class Kind { kList, kBool, kIntRange, kAction };`
  - `struct Choice { std::string_view value; std::string_view label_id; };`
  - `struct Row { Tab tab; std::string_view label_id; std::string_view cvar; Kind kind; std::span<const Choice> choices; int lo, hi, step; bool restart; };`
  - `std::span<const Row> Rows();`
  - `bool RowVisible(const Row&, std::string_view upscaler_value);`
  - `std::string StepValue(const Row&, std::string_view current, int dir);`
    - for a list it moves to the neighbouring choice and clamps at the ends; an unknown current value returns `choices[0].value`;
    - a bool flips (`true`/`false`);
    - an int range adds `dir * step` and clamps to `[lo, hi]`.
  - `std::string_view Text(std::string_view label_id, std::string_view lang);` falls back to `en`, then to the id itself.
  - The row table follows the spec Goals table. Sharpness is two rows, FSR (cvar `present_fsr_sharpness_reduction`, 0.0–2.0 step 0.25 stored as a string) and CAS (`present_cas_additional_sharpness`, 0.0–1.0 step 0.1). The doubles use `Kind::kList` with fixed choices. The performance overlay is `Kind::kAction` with label `debug_overlay` and an empty cvar.

- [ ] **Step 1: Write the failing tests**
  - `sharpness_row_visibility`:
    - the FSR sharpness row is visible only for `"fsr"`;
    - the CAS row only for `"cas"`;
    - neither for `"bilinear"`.
  - `list_steps_clamp`: `StepValue(upscaler_row, "fsr", +1)` == `"fsr"`, and `StepValue(upscaler_row, "bilinear", -1)` == `"bilinear"`.
  - `unknown_value_steps_to_first`: `StepValue(resolution_row, "1280x720", +1)` == `"720p"`.
  - `int_range_clamps`:
    - `StepValue(volume_row, "100", +1)` == `"100"`;
    - `StepValue(volume_row, "0", -1)` == `"0"`;
    - `StepValue(volume_row, "50", +1)` == `"55"`.
  - `bool_flips`: `StepValue(vsync_row, "true", +1)` == `"false"`.
  - `strings_complete`: every `label_id` used by `Rows()` and its `choices` has a non-empty PT and EN entry.
  - `language_rows`: the game-language choices are exactly `{"1","4","5"}`.
- [ ] **Step 2:** Run `bash tools/run_cpp_tests.sh`. Expected: compile failure.
- [ ] **Step 3:** Implement the rows and strings. PT labels follow `docs/PS5-SETTINGS.md` wording: Graphics → "Gráficos", "Resolução de saída", "Escala de renderização", "Upscaler", "Nitidez", "VSync"; Audio → "Áudio", "Volume", "Mudo"; Gameplay → "Jogo", "Idioma do jogo", "Idioma do menu"; Debug → "Depuração", "Overlay de desempenho", "Nível de log". Footer: "✕ Selecionar  ○ Voltar  L1/R1 Aba". Restart tag: "Após reiniciar". Close notice: "Algumas mudanças valem na próxima vez que o jogo iniciar."
- [ ] **Step 4:** Run the tests. Expected: all pass.
- [ ] **Step 5:** Implement `ds2_settings_cvars.cpp`. Call `ApplyAudioGain()` from `Ds2App::OnPostSetup` and from change callbacks registered with `rex::cvar::RegisterChangeCallback` for both audio cvars. Build the PS5 target. Expected: links.
- [ ] **Step 6:** Commit (`Add settings rows, PT/EN strings and DS2 audio volume`).

### Task 4: Themed menu dialog, poller and input suppression

**Files:**
- Create: `src/app/ds2_settings_menu.h`, `src/app/ds2_settings_menu.cpp`
- Create: `src/app/ds2_menu_theme.h`, `src/app/ds2_menu_theme.cpp`, with the `ImDrawList` helpers
- Create: `assets/fonts/Roboto-Medium.ttf` and `assets/fonts/LICENSE-Roboto.txt`, copied from `rexglue-sdk-ps5/thirdparty/imgui/misc/fonts/` and the Apache 2.0 text
- Create: `cmake/ds2_embed_font.cmake`, which generates `${CMAKE_BINARY_DIR}/generated/ds2_menu_font.inc` (an `unsigned char` array and its size) from the TTF with `file(READ ... HEX)`
- Modify: `src/app/ds2_app.h`: `OnCreateDialogs` starts the menu, `OnConfigureFonts` adds the font, and `OnShutdown` stops the poller
- Modify: `CMakeLists.txt`

**Interfaces:**
- Consumes: Task 1 `SetStateFilter`, `GetUnfilteredState`, `ToggleDebugOverlay`, `IsDebugOverlayVisible`; Task 2 `InputModel`, `MoveRow`, `FirstVisibleRow`; Task 3 `Rows`, `RowVisible`, `StepValue`, `Text`.
- Produces:
  - `class ds2::SettingsMenu`
    - `SettingsMenu(rex::ReXApp& app, rex::ui::ImGuiDrawer* drawer, std::filesystem::path save_path);`
    - `void Start();` installs the filter and starts the poller.
    - `void Stop();` stops and joins the poller.
  - `ImFont* ds2::theme::LoadMenuFont(ImFontAtlas*);` 28 px; Latin-1 range `0x0020–0x00FF` plus `◄ ✕ ○` (U+25C4, U+2715, U+25CB); returns nullptr on failure.
  - `void ds2::theme::DrawPanel(ImDrawList*, ImVec2 min, ImVec2 max);` draws a chamfered frame (14 px corner cut), 3 glow strokes at decreasing alpha, and scanlines every 3 px at 4% alpha.
  - `void ds2::theme::DrawSelection(ImDrawList*, ImVec2 min, ImVec2 max);` draws the selection bar and the ◄ marker.

- [ ] **Step 1: Poller (`SettingsMenu::Start`).**
  - Runs every 16 ms: `GetUnfilteredState(0)` → `InputModel::Tick(buttons, now_ms, open_)`.
  - On `kToggle` it posts open or close to the UI thread through `app.app_context().CallInUIThreadDeferred`.
  - While the menu is open, other actions go into a mutex-guarded queue.
  - The `open_` and `combo_held_` flags are `std::atomic<bool>`.
- [ ] **Step 2: Filter.**
  - If `open_`, zero `state.gamepad`.
  - Otherwise, if `combo_held_`, clear the BACK and START bits.
- [ ] **Step 3: Dialog (an `ImGuiDialog` subclass, created on open and destroyed on close).**
  - `OnDraw` drains the queue and applies the actions:
    - tab changes reset the row to `FirstVisibleRow`;
    - up and down use `MoveRow`;
    - left and right go through `StepValue`, then `rex::cvar::SetFlagByName` and `rex::cvar::SaveConfig(save_path)`; a restart row is remembered;
    - the action row calls `ToggleDebugOverlay`;
    - B closes.
  - Drawing:
    - centred panel at 60% × 70% of the display;
    - a header strip with the 4 tab names, the active tab highlighted;
    - rows as "label .... value", with the "Após reiniciar" tag on restart rows;
    - the footer prompt.
  - On close with pending restart rows, a notice panel shows for 4 s, drawn by a short-lived dialog.
- [ ] **Step 4:** Build the PS5 target. Expected: links and signs.
- [ ] **Step 5:** Commit (`Add the DS2-styled PS5 settings menu`).

### Task 5: Docs, console verification and PR

**Files:**
- Create: `docs/PS5-SETTINGS.md`, the user text from the request, matching the v1 tabs (no Controls or Mods), plus a known-limitations line for Review Focus 1
- Modify: `docs/PS5.md` (link to it)

- [ ] **Step 1:** Write the docs. Commit (`Document the PS5 settings menu`).
- [ ] **Step 2:** Upload `eboot.bin`. On the console, check:
  - the menu opens and closes with touchpad + Options, and the game does not pause;
  - every row changes;
  - volume and mute are audible live;
  - `/data/ds2/ds2.toml` holds the values;
  - after a restart, the resolution, upscaler and game language apply.
- [ ] **Step 3:** Push both branches, open the PR on `renan-marcel/Dead-Space-2-Recomp-Ps5` with the verification results, and merge once the user confirms.
