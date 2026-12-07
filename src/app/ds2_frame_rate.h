#pragma once
// The 60 FPS option's rules (ds2_frame_rate.cpp, docs/PS5-SETTINGS.md), from mods/framerate.
// The engine targets a whole number of vblanks per frame (2 = the game's 30 FPS). No SDK
// dependencies; unit-tested on the host by tests/cpp/ds2_frame_rate_test.cpp.

#include <cstdint>

namespace ds2::frame_rate {

// Vblanks per frame for a ds2_frame_rate value: 60 -> 1, anything else -> 2 (the original).
constexpr int TargetVblanks(int fps) {
  return fps >= 60 ? 1 : 2;
}

// Displ_WaitForFrameLock's argument: at 60 FPS capped at one vblank; at 30, the game's own.
constexpr uint32_t FrameLockVblanks(uint32_t game_vblanks, int fps) {
  const uint32_t target = uint32_t(TargetVblanks(fps));
  return fps >= 60 && game_vblanks > target ? target : game_vblanks;
}

// The engine's target frame time to write, or a negative value to leave the game's own. At 30
// FPS the value is only written back (to two vblanks) after this option changed it.
constexpr float TargetFrameMs(int fps, float one_vblank_ms, float current_ms, bool changed) {
  (void)current_ms;
  if (fps >= 60) return one_vblank_ms;
  return changed ? one_vblank_ms * 2.0f : -1.0f;
}

}  // namespace ds2::frame_rate
