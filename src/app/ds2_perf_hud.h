#pragma once
// Performance indicators (docs/PS5-SETTINGS.md): a small panel in a corner of the screen with one
// line each for FPS, CPU, memory and GPU, each switched on in the settings menu's Performance
// tab. The panel is an ImGui dialog that exists only while at least one indicator is on.

#include <cstdint>
#include <functional>

#include "ds2_perf_stats.h"

struct ImFont;
namespace rex::ui {
class ImGuiDrawer;
}

namespace ds2 {

class PerfHudDialog;

class PerfHud {
 public:
  struct Host {
    rex::ui::ImGuiDrawer* drawer = nullptr;
    ImFont* font = nullptr;
    std::function<void(std::function<void()>)> post_to_ui;
    std::function<perf::Memory()> memory;  // Called on the UI thread about once a second.
  };

  explicit PerfHud(Host host);
  ~PerfHud();
  PerfHud(const PerfHud&) = delete;
  PerfHud& operator=(const PerfHud&) = delete;

  // Shows the panel if an indicator is on and follows later changes. Stop() ends that.
  void Start();
  void Stop();

 private:
  friend class PerfHudDialog;
  void Update();  // UI thread: opens or closes the panel to match the settings.
  void Draw();    // UI thread, from the dialog.
  void DialogClosed();
  void Sample();

  Host host_;
  bool started_ = false;
  bool stopped_ = false;
  PerfHudDialog* dialog_ = nullptr;

  // UI thread only.
  bool have_sample_ = false;
  perf::Counters last_{};
  uint64_t last_memory_ns_ = 0;
  perf::Rates rates_{};
  perf::Memory memory_{};
};

}  // namespace ds2
