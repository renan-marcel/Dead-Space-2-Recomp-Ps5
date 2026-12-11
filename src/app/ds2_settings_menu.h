#pragma once
// In-game settings menu (docs/PS5-SETTINGS.md). Opened with touchpad + Options (BACK + START),
// driven by the pad, drawn on the ReXGlue ImGui overlay only while open, saving every change to
// the config file. A host thread polls the pad at 60 Hz; the game sees no pad input while the
// menu is open, nor the combo buttons, nor buttons still held when it closes.

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

#include <rex/system/achievement_store.h>

#include "ds2_achievement_list.h"
#include "ds2_menu_input.h"

struct ImFont;

namespace rex::input {
class InputSystem;
}
namespace rex::ui {
class ImGuiDrawer;
}
namespace rex::system {
class KernelState;
}
namespace rex {
class Runtime;
}
namespace rex::ui {
class AchievementIconCache;
class ImmediateDrawer;
class ImmediateTexture;
}

namespace ds2 {

class SettingsMenuDialog;
struct AchievementsListener;  // The unlock callback's state (ds2_settings_menu.cpp).

class SettingsMenu {
 public:
  struct Host {
    rex::input::InputSystem* input = nullptr;
    rex::ui::ImGuiDrawer* drawer = nullptr;
    rex::ui::ImmediateDrawer* immediate_drawer = nullptr;  // For achievement icons (textures).
    rex::Runtime* runtime = nullptr;                        // For achievement icons (title XDBF).
    ImFont* font = nullptr;  // May be null: the ImGui default font is used.
    ImFont* title_font = nullptr;  // The header title. May be null: the menu font is used.
    std::filesystem::path save_path;
    std::function<void(std::function<void()>)> post_to_ui;
    std::function<void()> toggle_debug_overlay;
    std::function<bool()> debug_overlay_visible;
  };

  explicit SettingsMenu(Host host);
  ~SettingsMenu();

  // Installs the input filter and starts the poller. Call once the runtime is set up.
  void Start();
  // Stops and joins the poller and removes the filter.
  void Stop();

 private:
  friend class SettingsMenuDialog;
  friend struct AchievementsListener;

  void PollLoop();
  void OpenOnUiThread();
  void CloseOnUiThread();
  void DialogClosed();  // From the dialog's OnClose, on the UI thread.
  void Draw();          // From the dialog's OnDraw, on the UI thread.
  void Apply(menu::Action action);
  void SyncCursor();
  // Achievements tab. Rebuilt on open and on each unlock event (posted to the UI thread).
  void RefreshAchievements();
  void RegisterAchievementsListener();
  void UnregisterAchievementsListener();
  // The icon of catalog entry `index`, loaded on first use. Null when the title has none.
  rex::ui::ImmediateTexture* AchievementIcon(size_t index);

  Host host_;
  std::thread poller_;
  std::atomic<bool> stop_{false};
  std::atomic<bool> open_{false};
  menu::GuestGate gate_;  // Guest pad-read path only (InputSystem lock).

  std::mutex queue_mutex_;
  std::deque<menu::Action> queue_;

  // UI thread only.
  SettingsMenuDialog* dialog_ = nullptr;
  int tab_ = 0;
  int row_ = -1;
  bool restart_pending_ = false;
  std::vector<achievements::Line> ach_lines_;
  std::vector<rex::system::AchievementInfo> ach_infos_;  // Same order as ach_lines_.
  std::unique_ptr<rex::ui::AchievementIconCache> ach_icons_;
  int ach_cursor_ = 0;
  rex::system::KernelState* ach_kernel_ = nullptr;  // Set in Start(); the kernel outlives the menu.
  uint64_t ach_handle_ = 0;
  std::shared_ptr<AchievementsListener> ach_listener_;
};

}  // namespace ds2
