// Dead Space 2 (Xbox 360) - ReXGlue recompiled project.
//
// Built on the SDK app template (rex::ReXApp, src/ui/rex_app.cpp). The template
// already does what the diagnostic probe (tools/diagnostics/r1_4_launch_probe_v16.cpp)
// had to re-implement by hand:
//   * SDL audio            (rex_app.cpp:310; probe :1553, R1-15)
//   * default input stack  (rex_app.cpp:311; probe :1570-1572, R1-19)
//   * GPU plugin load      (rex_app.cpp:317; probe :1584)
//   * cvar::Init + ApplyEnvironment, with replay for plugin cvars registered late
//                          (windowed_app_main_sdl.cpp:40-41; probe :1442 + :1595, R1-24)
//   * persistent shader storage (rex_app.cpp:460-465; probe :1831-1845, R1-27)
//   * persistent user data (user folder / --user_data_root; probe R1_27_USER_ROOT)
//   * window close -> TerminateTitle + exit (rex_app.cpp:498-512; probe :560, :1668, R1-31)
//
// What the template does NOT do, and this file adds:
//   1. Defaults gpu_plugin=xenos and mnk_mode=true (the template's gpu_plugin default is
//      empty = no GPU; the launcher always set REX_MNK_MODE=true, r1_4_launch_v24.py:1007),
//      V-Sync'd presentation and a persistent Vulkan pipeline cache.
//      Command line, REX_<FLAG> env and ds2.toml still win.
//   2. Mounts the retail disc image with the SDK's DiscImageDevice at \Device\Cdrom0 and
//      points game: and d: at it (probe :1693-1712, R1-6). The template only mounts a host
//      folder.
#pragma once

#include <rex/cvar.h>
#include <rex/filesystem.h>
#include <rex/filesystem/devices/disc_image_device.h>
#include <rex/filesystem/devices/host_path_device.h>
#include <rex/filesystem/vfs.h>
#include <rex/logging.h>
#include <rex/platform.h>
#include <rex/rex_app.h>
#include <rex/runtime.h>
#include <rex/system.h>
#include <rex/ui/keybinds.h>
#include "ds2_startup_provenance.h"
#if REX_PLATFORM_PROSPERO
#include <imgui.h>
#include <rex/input/input_system.h>
#include <rex/system/xmemory.h>
#include "ds2_menu_theme.h"
#include "ds2_perf_hud.h"
#include "ds2_settings_cvars.h"
#include "ds2_settings_menu.h"
#endif

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <vector>
#if defined(DS2_TARGET_TU2)
#include "ds2_disc_swap.h"
#endif

REXCVAR_DEFINE_STRING(ds2_iso, "", "DS2",
                      "Boot disc ISO or extracted disc folder. Empty: the first *.iso next to the "
                      "executable or in game_data_root; with none, game_data_root is used as an "
                      "extracted disc folder.");

REXCVAR_DECLARE(bool, perf_trace);  // defined in ds2_settings_cvars.cpp

class Ds2App : public rex::ReXApp {
 public:
  using rex::ReXApp::ReXApp;

  static std::unique_ptr<rex::ui::WindowedApp> Create(rex::ui::WindowedAppContext& ctx) {
    return std::unique_ptr<Ds2App>(new Ds2App(ctx, "ds2", PPCImageConfig));
  }

 protected:
  // Same CVar-backed host binding API as ReXApp's F4 overlay (rex_app.cpp:412).
  // RequestClose follows the normal close-button/Alt+F4 path (window.h:194).
  void OnCreateDialogs(rex::ui::ImGuiDrawer*) override {
    rex::ui::RegisterBind("bind_exit_game", "F10", "Exit game (same as Alt+F4)", [this] {
      REXLOG_INFO("DS2_EXIT_SHORTCUT requested");
      window()->RequestClose();
    });
  }

#if REX_PLATFORM_PROSPERO
  // In-game settings menu (docs/PS5-SETTINGS.md). The font is added while the ImGui drawer is
  // created (before the runtime); the menu starts once the runtime and its pad input exist.
  void OnConfigureFonts(ImFontAtlas* atlas) override {
    menu_font_ = ds2::theme::LoadMenuFont(atlas, 30.0f);
    // The title is drawn at 44 px (the menu's 1080p reference); the font is added at that size.
    title_font_ = ds2::theme::LoadTitleFont(atlas, 44.0f);
  }

  void OnPostSetup() override {
    ds2::settings::InstallAudioGain();
    ds2::SettingsMenu::Host host;
    host.input = static_cast<rex::input::InputSystem*>(runtime()->input_system());
    host.drawer = imgui_drawer();
    host.immediate_drawer = immediate_drawer();  // Achievement icon textures.
    host.runtime = runtime();
    host.font = menu_font_;
    host.title_font = title_font_;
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

  void OnShutdown() override {
    if (settings_menu_) settings_menu_->Stop();
    if (perf_hud_) perf_hud_->Stop();
  }
#endif

  // game_data_root must be a folder holding default.xex: ConstructRuntime checks
  // game_data_root/default.xex before loading (rex_app.cpp:265-284). tools/build.py stages
  // the user's XEX into <exe>/game/, which is the default here.
  void OnConfigurePaths(rex::PathConfig& paths) override {
    if (!paths.game_data_root.empty()) return;
    std::error_code ec;
    auto staged = rex::filesystem::GetExecutableFolder() / "game";
    if (std::filesystem::is_directory(staged, ec)) paths.game_data_root = staged;
  }

  // After ds2.toml is loaded and before SetupPresentation reads gpu_plugin.
  void OnPostInitLogging() override {
    ds2::provenance::LogFlag("before_ds2_default", "gpu_plugin");
    DefaultFlag("gpu_plugin", "xenos");
    ds2::provenance::LogFlag("after_ds2_default", "gpu_plugin");
    ds2::provenance::LogFlag("before_ds2_default", "mnk_mode");
    DefaultFlag("mnk_mode", "true");
    ds2::provenance::LogFlag("after_ds2_default", "mnk_mode");
    // The SDK's swapchain prefers IMMEDIATE (no V-Sync), which tears; vsync=true only paces
    // the guest. Off here, the presenter falls back to MAILBOX or FIFO.
    ds2::provenance::LogFlag("before_ds2_default", "vulkan_allow_present_mode_immediate");
    DefaultFlag("vulkan_allow_present_mode_immediate", "false");
    ds2::provenance::LogFlag("after_ds2_default", "vulkan_allow_present_mode_immediate");
    // Frame trace (tools/perf_trace): ds2.toml `perf_trace = true` turns on the SDK's capture by
    // seeding REX_PERF_TRACE, read when the Vulkan command processor starts. The capture folder
    // goes to the user data root, because the default relative folder lives under read-only /app0.
    if (REXCVAR_GET(perf_trace) && !std::getenv("REX_PERF_TRACE")) {
      const auto trace_dir = (user_data_root() / "perf_trace").string();
#if REX_PLATFORM_WIN32
      _putenv_s("REX_PERF_TRACE", "1");
      if (!std::getenv("REX_PERF_TRACE_DIR")) _putenv_s("REX_PERF_TRACE_DIR", trace_dir.c_str());
#else
      setenv("REX_PERF_TRACE", "1", 0);
      if (!std::getenv("REX_PERF_TRACE_DIR")) setenv("REX_PERF_TRACE_DIR", trace_dir.c_str(), 0);
#endif
    }
#if REX_PLATFORM_PROSPERO
    // Custom textures (experimental, docs/PS5-SETTINGS.md): the SDK's relative defaults would
    // resolve under the read-only /app0, so the dumps and the pack live in the user data folder
    // (/data/ds2). A path set in ds2.toml, the menu override or REX_<FLAG> still wins. Without the
    // SDK's custom textures the cvars do not exist and this does nothing.
    if (!user_data_root().empty()) {
      const auto textures = user_data_root() / "custom_textures";
      DefaultFlag("custom_textures_dump_path", (textures / "dump").string().c_str());
      DefaultFlag("custom_textures_pack_path", (textures / "pack").string().c_str());
    }
#endif
    // Keep compiled pipelines between runs (sdk/rexglue_ds2.patch, P4), so a shader only
    // stutters the first time it is seen. That cvar lives in the GPU plugin, registered after
    // this hook, so it is seeded through REX_<FLAG>, which the registry reads at registration.
    // Override it with --p4_vk_pipeline_cache_path or that env var; ds2.toml ranks below env.
    if (!cache_root().empty() && !std::getenv("REX_P4_VK_PIPELINE_CACHE_PATH")) {
      auto value = (cache_root() / "vk_pipelines.bin").string();
#if REX_PLATFORM_WIN32
      p4_cache_seeded_ = _putenv_s("REX_P4_VK_PIPELINE_CACHE_PATH", value.c_str()) == 0;
#else
      p4_cache_seeded_ = setenv("REX_P4_VK_PIPELINE_CACHE_PATH", value.c_str(), 0) == 0;
#endif
    }
  }

  // Runs after Runtime::Setup (VFS exists) and before LoadXexImage.
  void OnLoadXexImage(std::string& xex_image) override {
    ds2::provenance::Dump(p4_cache_seeded_);
    auto disc_path = FindDisc();
    if (disc_path.empty()) {
      REXLOG_INFO("ds2: no disc image; using game_data_root {} as the disc",
                  game_data_root().string());
      return;
    }
#if defined(DS2_TARGET_TU2)
    try {
      ds2::disc_swap::Prepare(*runtime(), disc_path, game_data_root());
    } catch (const std::exception& error) {
      Fail(error.what());
    }
#else
    auto* vfs = runtime()->file_system();
    constexpr const char* kCdrom = "\\Device\\Cdrom0";
    auto disc = std::make_unique<rex::filesystem::DiscImageDevice>(kCdrom, disc_path);
    if (!disc->Initialize() || !vfs->RegisterDevice(std::move(disc))) {
      Fail("Failed to mount disc image: " + disc_path.string());
    }
    // Same VFS as the probe: only the disc. SetupVfs mounted game_data_root (the staged XEX
    // folder) at Partition1 and a NullDevice at Harddisk0; the probe ran with neither.
    vfs->UnregisterSymbolicLink("game:");
    vfs->UnregisterSymbolicLink("d:");
    vfs->UnregisterDevice("\\Device\\Harddisk0\\Partition1");
    vfs->UnregisterDevice("\\Device\\Harddisk0");
    vfs->RegisterSymbolicLink("game:", kCdrom);
    vfs->RegisterSymbolicLink("d:", kCdrom);
    std::error_code ec;
    const bool tu = std::filesystem::is_regular_file(game_data_root() / "default.xexp", ec);
    // Base build (src/): a title-update patch would be applied to the image while the recompiled code
    // stays pre-patch. Refuse it.
    if (tu) {
      Fail("game\\default.xexp found: this build is the unpatched (base) recomp and cannot run a title "
           "update. Remove default.xexp, or build the TU2 target (docs/BUILDING.md).");
    }
    REXLOG_INFO("ds2: mounted {} at {} (game:, d:); loading {}", disc_path.string(), kCdrom, xex_image);
#endif
  }

#if defined(DS2_TARGET_TU2)
  void OnPreLaunchModule() override {
    try { ds2::disc_swap::RegisterImport(*runtime()); }
    catch (const std::exception& error) { Fail(error.what()); }
  }
#endif

 private:
  bool p4_cache_seeded_ = false;
#if REX_PLATFORM_PROSPERO
  ImFont* menu_font_ = nullptr;
  ImFont* title_font_ = nullptr;
  std::unique_ptr<ds2::SettingsMenu> settings_menu_;
  std::unique_ptr<ds2::PerfHud> perf_hud_;
#endif
  static void DefaultFlag(const char* name, const char* value) {
    if (!rex::cvar::GetFlagInfo(name) || rex::cvar::GetFlagSource(name) != rex::cvar::Source::kDefault) return;
    rex::cvar::SetFlagByName(name, value);
  }

  [[noreturn]] static void Fail(const std::string& msg) {
    REXLOG_ERROR("{}", msg);
    rex::ShowSimpleMessageBox(rex::SimpleMessageBoxType::Error, msg);
    rex::FlushLogging();
    std::_Exit(1);
  }

  std::filesystem::path FindDisc() const {
    std::string flag = REXCVAR_GET(ds2_iso);
    if (!flag.empty()) {
      std::filesystem::path p = flag;
      std::error_code ec;
      const auto status = std::filesystem::status(p, ec);
#if defined(DS2_TARGET_TU2)
      if (std::filesystem::is_directory(status)) return p;
#endif
      if (!ec && std::filesystem::is_regular_file(status)) return p;
      // On the console, status() can fail for a large image (over 4 GiB) even though the file is
      // there. Log the error, then accept the image if it can be opened for reading.
      if (ec) {
        REXLOG_WARN("ds2_iso: status() failed for {}: {} ({})", flag, ec.message(), ec.value());
        if (std::ifstream probe(p, std::ios::binary); probe.good()) return p;
      }
      Fail("--ds2_iso must point to a disc image or extracted disc folder: " + flag);
    }
    for (const auto& dir : {rex::filesystem::GetExecutableFolder(), game_data_root()}) {
      std::error_code ec;
      if (dir.empty() || !std::filesystem::is_directory(dir, ec)) continue;
      std::vector<std::filesystem::path> isos;
      for (const auto& e : std::filesystem::directory_iterator(dir, ec)) {
        auto ext = e.path().extension().string();
        std::transform(ext.begin(), ext.end(), ext.begin(),
                       [](unsigned char c) { return char(std::tolower(c)); });
        if (ext == ".iso" && e.is_regular_file(ec)) isos.push_back(e.path());
      }
      if (!isos.empty()) {
        std::sort(isos.begin(), isos.end());
        return isos.front();
      }
    }
    return {};
  }
};
