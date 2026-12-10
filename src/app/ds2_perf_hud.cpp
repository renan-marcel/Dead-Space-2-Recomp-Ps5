#include "ds2_perf_hud.h"

#include <algorithm>
#include <chrono>
#include <cfloat>
#include <ctime>
#include <string>
#include <thread>
#include <vector>

#include <imgui.h>
#include <rex/cvar.h>
#include <rex/host_stats.h>
#include <rex/logging.h>
#include <rex/ui/imgui_dialog.h>

#include "ds2_menu_theme.h"
#include "ds2_settings_cvars.h"

namespace ds2 {

namespace {

constexpr uint64_t kSampleNs = 500'000'000;  // Rates are averaged over half a second.
constexpr uint64_t kMemoryNs = 1'000'000'000;
constexpr float kTextPx = 22.0f;  // At 1080p; scaled with the display height.

uint64_t SteadyNs() {
  return uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(
                      std::chrono::steady_clock::now().time_since_epoch())
                      .count());
}

uint64_t ProcessCpuNs() {
  timespec ts{};
  if (clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &ts) != 0) return 0;
  return uint64_t(ts.tv_sec) * 1'000'000'000ull + uint64_t(ts.tv_nsec);
}

perf::Counters ReadCounters() {
  perf::Counters c;
  c.wall_ns = SteadyNs();
  c.guest_swaps = rex::host_stats::guest_swaps.load(std::memory_order_relaxed);
  c.cpu_ns = ProcessCpuNs();
  c.gpu_busy_ns = rex::host_stats::gpu_busy_ns.load(std::memory_order_relaxed);
  return c;
}

}  // namespace

class PerfHudDialog final : public rex::ui::ImGuiDialog {
 public:
  PerfHudDialog(rex::ui::ImGuiDrawer* drawer, PerfHud* hud) : ImGuiDialog(drawer), hud_(hud) {}
  void RequestClose() { Close(); }

 protected:
  void OnDraw(ImGuiIO&) override { hud_->Draw(); }
  void OnClose() override { hud_->DialogClosed(); }

 private:
  PerfHud* hud_;
};

PerfHud::PerfHud(Host host) : host_(std::move(host)) {}

PerfHud::~PerfHud() {
  Stop();
}

void PerfHud::Start() {
  if (started_ || !host_.drawer || !host_.post_to_ui) return;
  started_ = true;
  for (const char* name : settings::kHudCvars) {
    rex::cvar::RegisterChangeCallback(name, [this](std::string_view, std::string_view) {
      host_.post_to_ui([this] { Update(); });
    });
  }
  host_.post_to_ui([this] { Update(); });
}

void PerfHud::Stop() {
  if (!started_ || stopped_) return;
  stopped_ = true;
  for (const char* name : settings::kHudCvars) rex::cvar::UnregisterChangeCallbacks(name);
}

void PerfHud::Update() {
  const settings::HudSettings s = settings::Hud();
  const bool any = s.fps || s.cpu || s.memory || s.gpu;
  if (any && !stopped_ && !dialog_) {
    have_sample_ = false;
    last_memory_ns_ = 0;
    dialog_ = new PerfHudDialog(host_.drawer, this);  // Deletes itself when closed.
    REXLOG_INFO("DS2_PERF_HUD shown (fps={} cpu={} memory={} gpu={} gpu_timing={})", s.fps,
                s.cpu, s.memory, s.gpu,
                rex::host_stats::gpu_timing_available.load(std::memory_order_relaxed));
  } else if ((!any || stopped_) && dialog_) {
    dialog_->RequestClose();
  }
}

void PerfHud::DialogClosed() {
  dialog_ = nullptr;
  REXLOG_INFO("DS2_PERF_HUD hidden");
}

void PerfHud::Sample() {
  const perf::Counters now = ReadCounters();
  if (!have_sample_) {
    last_ = now;
    have_sample_ = true;
  } else if (now.wall_ns - last_.wall_ns >= kSampleNs) {
    static const unsigned cores = std::max(1u, std::thread::hardware_concurrency());
    rates_ = perf::ComputeRates(last_, now, cores);
    last_ = now;
  }
  if (host_.memory && (last_memory_ns_ == 0 || now.wall_ns - last_memory_ns_ >= kMemoryNs)) {
    memory_ = host_.memory();
    last_memory_ns_ = now.wall_ns;
  }
}

void PerfHud::Draw() {
  Sample();
  const settings::HudSettings s = settings::Hud();
  const bool gpu_timing = rex::host_stats::gpu_timing_available.load(std::memory_order_relaxed);
  const std::vector<std::string> lines =
      perf::HudLines({s.fps, s.cpu, s.memory, s.gpu}, rates_, memory_, gpu_timing,
                     settings::MenuLanguage());
  if (lines.empty()) return;

  ImFont* font = host_.font ? host_.font : ImGui::GetFont();
  const ImVec2 display = ImGui::GetIO().DisplaySize;
  const float scale = std::max(0.5f, display.y / 1080.0f);
  const float px = kTextPx * scale;
  const float pad = 14.0f * scale;
  const float line_h = px * 1.25f;
  float text_w = 0;
  for (const std::string& line : lines) {
    text_w = std::max(text_w, font->CalcTextSizeA(px, FLT_MAX, 0.0f, line.c_str()).x);
  }
  const perf::Vec2 panel{text_w + pad * 2, line_h * float(lines.size()) + pad * 2 - (line_h - px)};
  const perf::Vec2 origin =
      perf::HudOrigin(s.position, {display.x, display.y}, panel, 24.0f * scale);

  ImDrawList* dl = ImGui::GetForegroundDrawList();
  const ImVec2 min(origin.x, origin.y), max(origin.x + panel.x, origin.y + panel.y);
  theme::DrawPanel(dl, min, max, 10.0f * scale);
  float y = min.y + pad;
  for (const std::string& line : lines) {
    dl->AddText(font, px, ImVec2(min.x + pad, y), theme::kSelected, line.c_str());
    y += line_h;
  }
}

}  // namespace ds2
