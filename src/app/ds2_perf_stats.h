#pragma once
// Pure helpers for the performance indicators (docs/PS5-SETTINGS.md): rates from two counter
// snapshots, the HUD's text lines and where the HUD sits. No SDK or ImGui dependencies;
// unit-tested on the host by tests/cpp/ds2_perf_stats_test.cpp.

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <string>
#include <string_view>
#include <vector>

namespace ds2::perf {

// Monotonic totals, read together.
struct Counters {
  uint64_t wall_ns = 0;      // Steady clock.
  uint64_t guest_swaps = 0;  // Frames the game presented.
  uint64_t cpu_ns = 0;       // CPU time used by the whole process, all threads.
  uint64_t gpu_busy_ns = 0;  // GPU time spent on the game's command buffers.
};

struct Rates {
  double fps = 0;
  double frame_ms = 0;  // Average time between the game's frames.
  double cpu_pct = 0;   // Of all the cores the process can use.
  double gpu_pct = 0;   // Of the wall time.
  double gpu_ms = 0;    // GPU time per game frame.
};

struct Memory {
  uint64_t used_bytes = 0;
  uint64_t total_bytes = 0;
};

struct HudConfig {
  bool fps = false;
  bool cpu = false;
  bool memory = false;
  bool gpu = false;
};

struct Vec2 {
  float x = 0;
  float y = 0;
  bool operator==(const Vec2&) const = default;
};

inline Rates ComputeRates(const Counters& a, const Counters& b, unsigned cores) {
  Rates r;
  if (b.wall_ns <= a.wall_ns) return r;
  const double wall = double(b.wall_ns - a.wall_ns);
  const double frames = b.guest_swaps > a.guest_swaps ? double(b.guest_swaps - a.guest_swaps) : 0;
  const double cpu = b.cpu_ns > a.cpu_ns ? double(b.cpu_ns - a.cpu_ns) : 0;
  const double gpu = b.gpu_busy_ns > a.gpu_busy_ns ? double(b.gpu_busy_ns - a.gpu_busy_ns) : 0;
  r.fps = frames * 1e9 / wall;
  r.cpu_pct = std::min(100.0, cpu * 100.0 / (wall * double(std::max(cores, 1u))));
  r.gpu_pct = std::min(100.0, gpu * 100.0 / wall);
  if (frames > 0) {
    r.frame_ms = wall / frames / 1e6;
    r.gpu_ms = gpu / frames / 1e6;
  }
  return r;
}

namespace detail {
template <typename... Args>
std::string Format(const char* fmt, Args... args) {
  char buf[64];
  std::snprintf(buf, sizeof(buf), fmt, args...);
  return buf;
}
}  // namespace detail

// One line per indicator that is on, in the order FPS, CPU, MEM, GPU. `gpu_timing` is false when
// the GPU cannot time its work; the GPU line then says so.
inline std::vector<std::string> HudLines(const HudConfig& cfg, const Rates& r, const Memory& mem,
                                         bool gpu_timing, std::string_view lang) {
  std::vector<std::string> lines;
  if (cfg.fps) lines.push_back(detail::Format("FPS  %.0f  (%.1f ms)", r.fps, r.frame_ms));
  if (cfg.cpu) lines.push_back(detail::Format("CPU  %.0f%%", r.cpu_pct));
  if (cfg.memory) {
    lines.push_back(detail::Format("MEM  %llu / %llu MB",
                                   static_cast<unsigned long long>(mem.used_bytes >> 20),
                                   static_cast<unsigned long long>(mem.total_bytes >> 20)));
  }
  if (cfg.gpu) {
    lines.push_back(gpu_timing ? detail::Format("GPU  %.0f%%  (%.1f ms)", r.gpu_pct, r.gpu_ms)
                               : std::string(lang == "pt" ? "GPU  n/d" : "GPU  n/a"));
  }
  return lines;
}

// Top-left corner of the HUD panel for `corner` (top_right, top_left, bottom_right,
// bottom_left; anything else is top_right).
inline Vec2 HudOrigin(std::string_view corner, Vec2 display, Vec2 panel, float margin) {
  const bool left = corner == "top_left" || corner == "bottom_left";
  const bool bottom = corner == "bottom_right" || corner == "bottom_left";
  return {left ? margin : display.x - panel.x - margin,
          bottom ? display.y - panel.y - margin : margin};
}

}  // namespace ds2::perf
