// Dead Space 2 (Xbox 360) - ReXGlue recompiled project.
//
// Built on rex::app::TitleApp (ReXGlue 0.14). The title's disc is chosen here and handed to the
// SDK as the title's game root: the SDK mounts an extracted folder as a host directory and a
// GDFX image (*.iso) as a disc image, by detecting the file itself.
#pragma once

#include <rex/app/title_app.h>
#include <rex/kernel/title_paths.h>
#include <rex/kernel/title_runtime.h>
#include <rex/logging/log_category.h>
#include <rex/platform/file.h>
#include <rex/platform/process.h>
#include <rex/setting.h>
#include <rex/title.h>

#include "ds2_menu_theme.h"
#include "ds2_perf_hud.h"
#include "ds2_settings_cvars.h"
#include "ds2_settings_menu.h"

#include <rex/hid/input_system.h>
#include <rex/ui/ui_system.h>

#include <functional>
#include <imgui.h>

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <system_error>
#include <vector>

// Settings this program declares, registered in OnConfigure.
class Ds2Settings final : public rex::SettingOwner {
 public:
  Ds2Settings() : SettingOwner("ds2") {}

  REX_SETTING(std::string, ds2_iso, "",
              "Boot disc ISO or extracted disc folder. Empty: the first *.iso next to the "
              "executable or in the game folder; with none, the game folder is used as the disc.");

  // The in-game settings menu (ds2_settings_cvars.cpp). The menu saves these to menu_file.
  REX_SETTING(std::filesystem::path, menu_file, "{app.root}/ds2.toml",
              "Config file the in-game settings menu saves to and loads at startup");
  REX_SETTING(std::string, menu_language, "pt", "Settings menu language: pt, en",
              rex::Allowed("pt", "en"));
  REX_SETTING(int32_t, audio_volume, 100, "Output volume, 0-100", rex::Range{0, 100});
  REX_SETTING(bool, audio_mute, false, "Mute audio output");
  REX_SETTING(bool, hud_fps, false, "Show the FPS indicator");
  REX_SETTING(bool, hud_cpu, false, "Show the CPU usage indicator");
  REX_SETTING(bool, hud_memory, false, "Show the memory usage indicator");
  REX_SETTING(bool, hud_gpu, false, "Show the GPU usage indicator");
  REX_SETTING(std::string, hud_position, "top_right",
              "Indicator corner: top_right, top_left, bottom_right, bottom_left",
              rex::Allowed("top_right", "top_left", "bottom_right", "bottom_left"));
  REX_SETTING(int32_t, frame_rate, 30, "Game frame rate: 30 (original) or 60 (experimental)",
              rex::Range{30, 60});
  // Shown in the menu, no effect in this build (the 0.14 presenter has no upscaler settings).
  REX_SETTING(int32_t, resolution_scale, 1, "Render scale, no effect in this build", rex::Range{1, 3});
  REX_SETTING(std::string, present_effect, "bilinear", "Upscaler, no effect in this build",
              rex::Allowed("bilinear", "cas", "fsr"));
  REX_SETTING(std::string, present_fsr_sharpness, "1", "FSR sharpness, no effect in this build",
              rex::Allowed("0", "0.25", "0.5", "0.75", "1", "1.25", "1.5", "1.75", "2"));
  REX_SETTING(std::string, present_cas_sharpness, "0.5", "CAS sharpness, no effect in this build",
              rex::Allowed("0", "0.1", "0.2", "0.3", "0.4", "0.5", "0.6", "0.7", "0.8", "0.9", "1"));
};

class Ds2App : public rex::app::TitleApp {
 public:
  Ds2App() : TitleApp("ds2", kPPCImageConfig) {}

 protected:
  rex::Result<void> OnConfigure(rex::SettingsRegistry& settings) override {
    // The launcher, ds2.toml and the docs use the 0.10 name, --ds2_iso. The alias table maps it to
    // the scoped name for the command line and the config file.
    settings.AddAlias("ds2_iso", "ds2.ds2_iso");
    return settings.Register(ds2_settings_);
  }

  // Runs after the title is loaded and before the guest starts: the menu's saved values and the
  // audio gain apply here, so they are in place when the game first reads them.
  rex::Result<void> OnTitleLaunch(rex::kernel::TitleRuntime& title) override {
    ds2::settings::LoadMenu();
    ds2::settings::ApplyAudioGain();
    StartMenuAndHud();
    return TitleApp::OnTitleLaunch(title);
  }

  // The settings menu (touchpad + Options) and the performance panel. Both run on the UI system the
  // SDK already has, so they start once the title is loaded and the UI is up.
  void StartMenuAndHud() {
    if (menu_ || hud_) return;
    rex::ui::IUISystem& ui = GetUI();
    menu_font_ = ds2::theme::LoadMenuFont(&ui.GetFonts(), 30.0f);

    ds2::SettingsMenu::Host menu_host;
    menu_host.input = &GetInput();
    menu_host.ui = &ui;
    menu_host.font = menu_font_;
    menu_host.post_to_ui = [&ui](std::function<void()> fn) { ui.PostTask(std::move(fn)); };
    menu_host.toggle_debug_overlay = [&ui] { ui.ToggleOverlay("debug"); };
    menu_host.debug_overlay_visible = [&ui] {
      auto overlay = ui.GetOverlay("debug");
      return overlay && *overlay != nullptr;
    };
    menu_ = std::make_unique<ds2::SettingsMenu>(std::move(menu_host));
    menu_->Start();

    ds2::PerfHud::Host hud_host;
    hud_host.ui = &ui;
    hud_host.font = menu_font_;
    hud_ = std::make_unique<ds2::PerfHud>(std::move(hud_host));
    hud_->Start();
  }

  // Runs before LaunchTitle mounts the game. Points the title's game root at the disc, so the
  // SDK mounts it (returning null keeps the default mount of game_root).
  rex::Result<std::shared_ptr<rex::filesystem::IFileSystemProvider>> CreateGameSource() override {
    const auto disc = FindDisc();
    if (!disc.empty()) {
      GetTitleRuntime().GetTitlePaths().game_root.Set(disc);
      REXLOG_INFO("ds2: disc {}", disc.string());
    }
    return std::shared_ptr<rex::filesystem::IFileSystemProvider>();
  }

 private:
  // ds2_iso when set (a disc image or an extracted folder, which must exist), else the first
  // *.iso next to the executable or in the game folder, else nothing (game_root applies).
  std::filesystem::path FindDisc() {
    const std::string flag = ds2_settings_.ds2_iso.Get();
    if (!flag.empty()) {
      std::filesystem::path path = flag;
      std::error_code ec;
      const auto status = std::filesystem::status(path, ec);
      if (!ec && (std::filesystem::is_regular_file(status) || std::filesystem::is_directory(status))) {
        return path;
      }
      // On the console, status() can fail for a large image (over 4 GiB) even though the file is
      // there. Log the error, then accept the image if it can be opened for reading.
      if (ec) {
        REXLOG_WARN("ds2_iso: status() failed for {}: {} ({})", flag, ec.message(), ec.value());
        if (std::ifstream probe(path, std::ios::binary); probe.good()) return path;
      }
      REXLOG_ERROR("ds2: --ds2_iso does not exist or cannot be opened: {}", flag);
      return {};
    }
    std::error_code ec;
    const auto exe_dir = rex::platform::GetExecutableFolder();
    const auto game_dir = GetTitleRuntime().GetTitlePaths().game_root.Get();
    for (const auto& dir : {exe_dir, game_dir}) {
      if (dir.empty() || !std::filesystem::is_directory(dir, ec)) continue;
      std::vector<std::filesystem::path> isos;
      for (const auto& e : std::filesystem::directory_iterator(dir, ec)) {
        auto ext = e.path().extension().string();
        std::transform(ext.begin(), ext.end(), ext.begin(),
                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if (ext == ".iso" && e.is_regular_file(ec)) isos.push_back(e.path());
      }
      if (!isos.empty()) {
        std::sort(isos.begin(), isos.end());
        return isos.front();
      }
    }
    return {};
  }

  Ds2Settings ds2_settings_;
  ImFont* menu_font_ = nullptr;
  std::unique_ptr<ds2::SettingsMenu> menu_;
  std::unique_ptr<ds2::PerfHud> hud_;
};
