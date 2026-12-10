#pragma once
// Performance indicators (docs/PS5-SETTINGS.md): a small panel in a corner of the screen with one
// line each for FPS, CPU, memory and GPU, each switched on in the settings menu's Performance
// tab. The panel is a UI dialog that lives for the whole run and draws nothing while no indicator
// is on; the settings are read every frame, so a change in the menu takes effect at once.
#include <cstdint>
#include <functional>

#include "ds2_perf_stats.h"

struct ImFont;
struct ImGuiIO;

namespace rex::ui {
class IUISystem;
}

namespace ds2 {

class PerfHudDialog;

class PerfHud {
 public:
  struct Host {
    rex::ui::IUISystem* ui = nullptr;
    ImFont* font = nullptr;
    std::function<perf::Memory()> memory;  // Called on the UI thread about once a second.
  };

  explicit PerfHud(Host host);
  ~PerfHud();

  PerfHud(const PerfHud&) = delete;
  PerfHud& operator=(const PerfHud&) = delete;

  // Adds the panel to the UI. Call once, on the UI thread.
  void Start();

  // UI thread, from the dialog. Returns true to keep the panel registered.
  bool Draw(ImGuiIO& io);

 private:
  void Sample();

  Host host_;
  bool started_ = false;

  // UI thread only.
  bool have_sample_ = false;
  perf::Counters last_{};
  uint64_t last_memory_ns_ = 0;
  perf::Rates rates_{};
  perf::Memory memory_{};
};

}  // namespace ds2
