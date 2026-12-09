#pragma once
// In-game settings menu (docs/PS5-SETTINGS.md). Opened with touchpad + Options (BACK + START),
// driven by the pad, drawn on the ReXGlue ImGui overlay only while open, saving every change to
// the menu file. A host thread polls the pad at 60 Hz. While the menu is open its dialog holds the
// UI input block, so the game sees no pad input; the menu reads the pad with GetStateUnblocked.

#include <atomic>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <functional>
#include <mutex>
#include <thread>

#include "ds2_menu_input.h"

struct ImFont;
struct ImGuiIO;

namespace rex::hid {
class IInputSystem;
}
namespace rex::ui {
class IUISystem;
}

namespace ds2 {

class SettingsMenuDialog;

class SettingsMenu {
 public:
  struct Host {
    rex::hid::IInputSystem* input = nullptr;
    rex::ui::IUISystem* ui = nullptr;
    ImFont* font = nullptr;  // May be null: the ImGui default font is used.
    std::function<void(std::function<void()>)> post_to_ui;
    std::function<void()> toggle_debug_overlay;
    std::function<bool()> debug_overlay_visible;
  };

  explicit SettingsMenu(Host host);
  ~SettingsMenu();

  // Starts the pad poller. Call once the runtime is set up.
  void Start();
  // Stops and joins the poller.
  void Stop();

 private:
  friend class SettingsMenuDialog;

  void PollLoop();
  void OpenOnUiThread();
  void CloseOnUiThread();
  void DialogClosed();   // From the dialog's OnClose, on the UI thread.
  bool Draw(ImGuiIO& io);  // From the dialog's Draw, on the UI thread. False closes it.
  void Apply(menu::Action action);
  void SyncCursor();

  Host host_;
  std::thread poller_;
  std::atomic<bool> stop_{false};
  std::atomic<bool> open_{false};

  std::mutex queue_mutex_;
  std::deque<menu::Action> queue_;

  // UI thread only.
  bool showing_ = false;
  bool closing_ = false;
  int tab_ = 0;
  int row_ = -1;
  bool restart_pending_ = false;
};

}  // namespace ds2
