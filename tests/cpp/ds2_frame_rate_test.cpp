#include "ds2_frame_rate.h"
#include "mini_test.h"

using namespace ds2::frame_rate;

TEST_CASE(target_vblanks_by_frame_rate) {
  CHECK(TargetVblanks(60) == 1);
  CHECK(TargetVblanks(30) == 2);
  CHECK(TargetVblanks(45) == 2);  // Only 30 and 60 exist; anything else is the original.
}

TEST_CASE(frame_lock_capped_only_at_60) {
  CHECK(FrameLockVblanks(2, 60) == 1u);
  CHECK(FrameLockVblanks(1, 60) == 1u);
  CHECK(FrameLockVblanks(3, 60) == 1u);
  CHECK(FrameLockVblanks(2, 30) == 2u);  // 30 FPS: the game's own value.
  CHECK(FrameLockVblanks(3, 30) == 3u);
}

TEST_CASE(target_frame_change) {
  constexpr float kVblank = 16.683f;
  // 60 FPS: always one vblank.
  CHECK(TargetFrameMs(60, kVblank, 2 * kVblank, false) == kVblank);
  // Back to 30 after having changed it: restore two vblanks once.
  CHECK(TargetFrameMs(30, kVblank, kVblank, true) == 2 * kVblank);
  // 30 FPS and never changed: leave the game's value alone.
  CHECK(TargetFrameMs(30, kVblank, kVblank, false) < 0);
}
