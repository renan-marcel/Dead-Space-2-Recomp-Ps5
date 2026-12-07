// The settings menu's frame-rate option (docs/PS5-SETTINGS.md): mods/framerate built into the
// PS5 title, switched live by ds2_frame_rate instead of the mod's settings.
//
// EARS::Time keeps g_targetFrameTimeMSec = vblanks * ONE_FRAMETIME (1 / 59.94 s); the game sets
// vblanks = 2 once (SetTargetFrameRateFields in LevelServices), so it targets 30 FPS, and
// TimeManager::HandleEvents advances the game clock by at least that target. Displ_SwapScreens
// paces each frame with Displ_WaitForFrameLock(n), spinning until n vblanks have passed (n = 2
// in gameplay). At 60 FPS the target becomes one vblank and n is capped at one.
//
// Both functions are replaced by defining their symbol: the generated tree defines each guest
// function as a weak alias of __imp__<symbol>, so these strong definitions win at link time and
// call the original through __imp__. Only built where the mod API is off (it would define them
// too).

#include <bit>
#include <cstdint>
#include <cstring>

#include <rex/cvar.h>
#include <rex/logging.h>
#include <rex/ppc/context.h>

#include "ds2_frame_rate.h"

REXCVAR_DEFINE_INT32(ds2_frame_rate, 30, "DS2",
                     "Game frame rate: 30 (original) or 60 (experimental)")
    .range(30, 60)
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

namespace {

// ONE_FRAMETIME source and g_targetFrameTimeMSec per build (from the EARS::Time dynamic
// initialisers). The build is the one whose vblank value is ~16.68 ms.
struct TimeAddrs {
  uint32_t one_vblank_ms;
  uint32_t target_frame_ms;
};
constexpr TimeAddrs kBuilds[] = {{0x82D1B960, 0x82D1F740},   // retail
                                 {0x82D437E0, 0x82D475C0}};  // Title Update #2

float LoadF32(const uint8_t* base, uint32_t ea) {
  uint32_t u;
  std::memcpy(&u, base + ea, 4);
  return std::bit_cast<float>(std::byteswap(u));
}

void StoreF32(uint8_t* base, uint32_t ea, float value) {
  const uint32_t u = std::byteswap(std::bit_cast<uint32_t>(value));
  std::memcpy(base + ea, &u, 4);
}

const TimeAddrs* FindBuild(const uint8_t* base) {
  for (const TimeAddrs& b : kBuilds) {
    const float v = LoadF32(base, b.one_vblank_ms);
    if (v > 16.0f && v < 17.5f) return &b;
  }
  return nullptr;
}

// Game thread only (HandleEvents).
const TimeAddrs* g_build = nullptr;
bool g_changed = false;  // The target was rewritten by this option.
int g_logged_fps = 30;

void ApplyTargetFrame(uint8_t* base) {
  const int fps = REXCVAR_GET(ds2_frame_rate);
  if (fps < 60 && !g_changed) return;
  if (!g_build && !(g_build = FindBuild(base))) return;  // TV system not initialised yet.
  const float current = LoadF32(base, g_build->target_frame_ms);
  const float want = ds2::frame_rate::TargetFrameMs(fps, LoadF32(base, g_build->one_vblank_ms),
                                                    current, g_changed);
  if (want < 0) return;
  if (current != want) StoreF32(base, g_build->target_frame_ms, want);
  g_changed = fps >= 60;
  if (fps != g_logged_fps) {
    g_logged_fps = fps;
    REXLOG_INFO("DS2_FRAME_RATE {} FPS: target frame {:.3f} ms -> {:.3f} ms", fps, current, want);
  }
}

}  // namespace

extern "C" void __imp__EARS__Time__TimeManager__HandleEvents(PPCContext& __restrict ctx,
                                                             uint8_t* base);
extern "C" void EARS__Time__TimeManager__HandleEvents(PPCContext& __restrict ctx, uint8_t* base) {
  ApplyTargetFrame(base);
  __imp__EARS__Time__TimeManager__HandleEvents(ctx, base);
}

extern "C" void __imp__Displ_WaitForFrameLock_8290C710(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void Displ_WaitForFrameLock_8290C710(PPCContext& __restrict ctx, uint8_t* base) {
  const uint32_t game = ctx.r3.u32;
  const uint32_t capped = ds2::frame_rate::FrameLockVblanks(game, REXCVAR_GET(ds2_frame_rate));
  if (capped != game) ctx.r3.u64 = capped;
  __imp__Displ_WaitForFrameLock_8290C710(ctx, base);
}
