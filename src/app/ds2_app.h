// Dead Space 2 TU2 host on the ReXGlue title application framework.
#pragma once

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include <rex/app/title_app.h>
#include <rex/kernel/title_paths.h>
#include <rex/logging/log_category.h>
#include <rex/platform/file.h>
#include <rex/ui/ui_system.h>

#include "ds2_disc_swap.h"
#include "ds2_rex_diagnostic_pch.h"

#if REX_PLATFORM_PROSPERO
#include <imgui.h>
#include <rex/hid/input_system.h>
#include <rex/kernel/guest_memory.h>
#include <rex/kernel/heap.h>
#include "ds2_menu_theme.h"
#include "ds2_perf_hud.h"
#include "ds2_settings_cvars.h"
#include "ds2_settings_menu.h"
#endif

class Ds2App : public rex::app::TitleApp {
 public:
  Ds2App() : TitleApp("ds2", kPPCImageConfig) {}

 protected:
  rex::Result<void> OnConfigure(rex::SettingsRegistry& settings) override {
    REX_TRY_VOID(settings.Register(disc_settings_));
    settings.AddAlias("ds2_iso", "ds2.iso");
    settings.AddAlias("ds2_disc1_iso", "ds2.disc1_iso");
    settings.AddAlias("ds2_disc2_iso", "ds2.disc2_iso");
    settings.AddAlias("bind_exit_game", "ui.bind.exit_game");
    settings.AddAlias("p4_vk_pipeline_cache_path", "gpu.vulkan.pipeline_cache_path");

    using rex::SettingLayer;
    REX_TRY_VOID(settings.SetText(SettingLayer::kTitle, "title.game_root", "{app.root}/game"));
    REX_TRY_VOID(settings.SetText(SettingLayer::kTitle, "gpu.driver", "vulkan"));
    REX_TRY_VOID(settings.SetText(SettingLayer::kTitle, "hid.mnk_mode", "true"));
    REX_TRY_VOID(settings.SetText(SettingLayer::kTitle, "gpu.vulkan.allow_present_mode_immediate",
                                  "false"));
    REX_TRY_VOID(settings.SetText(SettingLayer::kTitle, "gpu.vulkan.pipeline_cache_path",
                                  "{app.cache_root}/vk_pipelines.bin"));
    return rex::Ok();
  }

  rex::Result<void> OnInit() override {
    if (!GetUI().IsHeadless()) {
      static constexpr rex::ui::OverlayConfig kExitBinding{
          "exit_game", {rex::VirtualKey::kF10},
          [](rex::ui::IUISystem&) -> std::unique_ptr<rex::ui::IDialog> {
            return std::make_unique<ExitBinding>();
          }};
      REX_TRY_VOID(GetUI().AddOverlays(std::span(&kExitBinding, 1)));
    }
#if REX_PLATFORM_PROSPERO
    ConfigureMenuFont(&GetUI().GetFonts());
    StartMenu();
#endif
    return rex::Ok();
  }

  rex::Result<void> OnTitleLaunch(rex::kernel::TitleRuntime& title) override {
    REX_TRY(auto disc, FindDisc(title.GetTitlePaths().game_root.Get()));
    return ds2::disc_swap::Prepare(title, disc, disc_settings_.disc1_iso.Get(),
                                   disc_settings_.disc2_iso.Get());
  }

  void OnShutdown() override {
#if REX_PLATFORM_PROSPERO
    StopMenu();
#endif
  }

#if REX_PLATFORM_PROSPERO
  // In-game settings menu (docs/PS5-SETTINGS.md). The font is added while the ImGui drawer is
  // created (before the runtime); the menu starts once the runtime and its pad input exist.
  void ConfigureMenuFont(ImFontAtlas* atlas) {
    menu_font_ = ds2::theme::LoadMenuFont(atlas, 30.0f);
  }

  void StartMenu() {
    ds2::settings::InstallAudioGain();
    ds2::SettingsMenu::Host host;
    host.input = static_cast<rex::input::InputSystem*>(runtime()->input_system());
    host.drawer = imgui_drawer();
    host.font = menu_font_;
    host.save_path = user_data_root() / "ds2.toml";
    host.post_to_ui = [this](std::function<void()> fn) {
      app_context().CallInUIThreadDeferred(std::move(fn));
    };
    host.toggle_debug_overlay = [this] { ToggleDebugOverlay(); };
    host.debug_overlay_visible = [this] { return IsDebugOverlayVisible(); };
    settings_menu_ = std::make_unique<ds2::SettingsMenu>(std::move(host));
    settings_menu_->Start();

    ds2::PerfHud::Host hud;
    hud.drawer = imgui_drawer();
    hud.font = menu_font_;
    hud.post_to_ui = [this](std::function<void()> fn) {
      app_context().CallInUIThreadDeferred(std::move(fn));
    };
    hud.memory = [this] { return GuestMemoryUse(); };
    perf_hud_ = std::make_unique<ds2::PerfHud>(std::move(hud));
    perf_hud_->Start();
  }

  // Guest memory in use: the reserved pages of the virtual heaps and of the physical heap (whose
  // 0xA0000000/0xC0000000/0xE0000000 views allocate from it), against the console's 512 MB.
  ds2::perf::Memory GuestMemoryUse() {
    ds2::perf::Memory m{0, 512ull << 20};
    rex::memory::Memory* memory = runtime() ? runtime()->memory() : nullptr;
    if (!memory) return m;
    auto add = [&m](rex::memory::BaseHeap* heap) {
      if (!heap) return;
      const uint64_t reserved = heap->GetTotalPageCount() - heap->GetUnreservedPageCount();
      m.used_bytes += reserved * heap->page_size();
    };
    for (uint32_t base : {0x00000000u, 0x40000000u, 0x80000000u, 0x90000000u}) {
      add(memory->LookupHeap(base));
    }
    add(memory->GetPhysicalHeap());
    return m;
  }

  void StopMenu() {
    if (settings_menu_) settings_menu_->Stop();
    if (perf_hud_) perf_hud_->Stop();
  }
#endif

 private:
  class ExitBinding final : public rex::ui::DialogBase {
   public:
    bool Draw(ImGuiIO&) override { return false; }
    bool OnToggle() override {
      REXLOG_INFO("DS2_EXIT_SHORTCUT requested");
      rex::app::RequestShutdown(0);
      return true;
    }
  };

  rex::Result<std::filesystem::path> FindDisc(const std::filesystem::path& game_root) const {
    if (!disc_settings_.iso.Get().empty()) {
      auto path = disc_settings_.iso.Get();
      std::error_code ec;
      const auto status = std::filesystem::status(path, ec);
      if (std::filesystem::is_directory(status) || std::filesystem::is_regular_file(status)) {
        return path;
      }
      return rex::Err<std::filesystem::path>(rex::ErrorCategory::kConfig,
                                          "ds2.iso must name a disc image or extracted folder");
    }

    for (const auto& dir : {rex::platform::GetExecutableFolder(), game_root}) {
      std::error_code ec;
      std::vector<std::filesystem::path> isos;
      for (std::filesystem::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
        auto ext = it->path().extension().string();
        std::transform(ext.begin(), ext.end(), ext.begin(),
                       [](unsigned char c) { return char(std::tolower(c)); });
        std::error_code type_error;
        if (ext == ".iso" && it->is_regular_file(type_error)) {
          isos.push_back(it->path());
        }
      }
      if (!isos.empty()) {
        return *std::min_element(isos.begin(), isos.end());
      }
    }
    return std::filesystem::path{};
  }

  ds2::disc_swap::Settings disc_settings_;
#if REX_PLATFORM_PROSPERO
  ImFont* menu_font_ = nullptr;
  std::unique_ptr<ds2::SettingsMenu> settings_menu_;
  std::unique_ptr<ds2::PerfHud> perf_hud_;
#endif
};
