#pragma once
// In-game settings menu (docs/PS5-SETTINGS.md). Opened with touchpad + Options (BACK + START),
// driven by the pad, drawn on the ReXGlue ImGui overlay only while open, saving every change to
// the config file. A host thread polls the pad at 60 Hz; the game sees no pad input while the
// menu is open, nor the combo buttons, nor buttons still held when it closes.

#include <atomic>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <functional>
#include <mutex>
#include <thread>

#include "ds2_menu_input.h"

struct ImFont;

namespace rex::input {
class InputSystem;
}
namespace rex::ui {
class ImGuiDrawer;
}

namespace ds2 {

class SettingsMenuDialog;

class SettingsMenu {
 public:
  struct Host {
    rex::input::InputSystem* input = nullptr;
    rex::ui::ImGuiDrawer* drawer = nullptr;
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

  void PollLoop();
  void OpenOnUiThread();
  void CloseOnUiThread();
  void DialogClosed();  // From the dialog's OnClose, on the UI thread.
  void Draw();          // From the dialog's OnDraw, on the UI thread.
  void Apply(menu::Action action);
  void SyncCursor();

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
};

}  // namespace ds2
