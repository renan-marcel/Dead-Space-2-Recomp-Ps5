#include "ds2_perf_stats.h"
#include "mini_test.h"

#include <cmath>
#include <string>

using namespace ds2::perf;

namespace {
bool Near(double a, double b) { return std::fabs(a - b) < 1e-6; }
constexpr uint64_t kSec = 1'000'000'000ull;
}  // namespace

TEST_CASE(rates_from_counter_deltas) {
  const Counters a{10 * kSec, 100, 4 * kSec, 2 * kSec};
  // 0.5 s later: 15 frames, 2 s of CPU time over 8 cores, 0.25 s of GPU work.
  const Counters b{10 * kSec + kSec / 2, 115, 6 * kSec, 2 * kSec + kSec / 4};
  const Rates r = ComputeRates(a, b, 8);
  CHECK(Near(r.fps, 30.0));
  CHECK(Near(r.frame_ms, 1000.0 / 30.0));
  CHECK(Near(r.cpu_pct, 50.0));
  CHECK(Near(r.gpu_pct, 50.0));
  CHECK(Near(r.gpu_ms, 250.0 / 15.0));
}

TEST_CASE(rates_without_frames_or_time) {
  const Counters a{kSec, 5, 0, 0};
  const Rates still = ComputeRates(a, Counters{2 * kSec, 5, 0, 0}, 8);
  CHECK(Near(still.fps, 0.0));
  CHECK(Near(still.frame_ms, 0.0));
  CHECK(Near(still.gpu_ms, 0.0));
  const Rates none = ComputeRates(a, a, 8);  // No time passed: nothing to divide by.
  CHECK(Near(none.fps, 0.0));
  CHECK(Near(none.cpu_pct, 0.0));
}

TEST_CASE(rates_clamp_to_100_percent) {
  // Overlapping GPU submissions and rounding can sum past the wall time.
  const Rates r = ComputeRates(Counters{0, 0, 0, 0}, Counters{kSec, 60, 20 * kSec, 2 * kSec}, 8);
  CHECK(Near(r.cpu_pct, 100.0));
  CHECK(Near(r.gpu_pct, 100.0));
  const Rates zero_cores = ComputeRates(Counters{0, 0, 0, 0}, Counters{kSec, 60, kSec / 2, 0}, 0);
  CHECK(Near(zero_cores.cpu_pct, 50.0));  // 0 cores reported: treated as one.
}

TEST_CASE(hud_lines_follow_the_toggles) {
  Rates r;
  r.fps = 29.97;
  r.frame_ms = 33.37;
  r.cpu_pct = 41.6;
  r.gpu_pct = 70.6;
  r.gpu_ms = 11.84;
  const Memory mem{312ull << 20, 512ull << 20};
  HudConfig all{true, true, true, true};
  auto lines = HudLines(all, r, mem, true, "pt");
  CHECK(lines.size() == 4);
  CHECK(lines[0] == "FPS  30  (33.4 ms)");
  CHECK(lines[1] == "CPU  42%");
  CHECK(lines[2] == "MEM  312 / 512 MB");
  CHECK(lines[3] == "GPU  71%  (11.8 ms)");

  HudConfig two{false, true, false, true};
  lines = HudLines(two, r, mem, false, "pt");
  CHECK(lines.size() == 2);
  CHECK(lines[0] == "CPU  42%");
  CHECK(lines[1] == "GPU  n/d");
  CHECK(HudLines(two, r, mem, false, "en")[1] == "GPU  n/a");
  CHECK(HudLines(HudConfig{}, r, mem, true, "pt").empty());
}

TEST_CASE(hud_origin_by_corner) {
  const Vec2 display{1920, 1080}, panel{300, 120};
  CHECK(HudOrigin("top_right", display, panel, 24) == (Vec2{1596, 24}));
  CHECK(HudOrigin("top_left", display, panel, 24) == (Vec2{24, 24}));
  CHECK(HudOrigin("bottom_right", display, panel, 24) == (Vec2{1596, 936}));
  CHECK(HudOrigin("bottom_left", display, panel, 24) == (Vec2{24, 936}));
  CHECK(HudOrigin("nonsense", display, panel, 24) == (Vec2{1596, 24}));  // Default corner.
}
