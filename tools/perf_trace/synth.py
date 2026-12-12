"""Writes a SYNTHETIC capture for validating the analyzer on the host.

The numbers are invented to exercise the analyzer: they are NOT measurements from a console.
Scenarios written in:
  * frame 120: a 22 ms synchronous pipeline creation on thread 2, an 8 ms fence wait, and a
    4 MiB streaming read in the same window. This is the slow frame the example report explains.
  * frame 50: GPU timestamps missing for two of its submissions.
  * frame 200: 37 events dropped during its window, so the frame is marked incomplete.
  * every 4th present uses the frame-blend intermediate image.
  * submissions per frame: 3 (multiple submissions per guest frame are normal).

Usage: python synth.py <output_path>
"""

from __future__ import annotations

import sys
from pathlib import Path

from format import (
    EVENT_FENCE_WAIT, EVENT_GPU_BUSY, EVENT_GUEST_FRAME, EVENT_LOST, EVENT_PRESENT,
    EVENT_PSO_CREATE, EVENT_STREAM_READ, EVENT_SUBMIT_PREP,
    FLAG_GPU_VALID, FLAG_PRESENT_BLEND, FLAG_PSO_SYNC, Event, write_capture,
)

FRAME_NS = 16_666_666  # just under 1000/60 ms, so normal frames are not counted as over budget
FRAMES = 300
META = {
    "example": True,
    "measured_on_console": False,
    "sdk_sha": "485e70067f900ed4fe07b72a057fc233aacc8499",
    "title_build": "synthetic",
    "workers": 2,
    "caches": "cold",
    "internal_resolution": "1280x720",
    "frame_blend": False,
    "console": "synthetic (host only)",
}


def build_events() -> list[Event]:
    events: list[Event] = []
    for f in range(1, FRAMES + 1):
        t0 = (f - 1) * FRAME_NS
        frame_dur = FRAME_NS
        if f == 120:
            frame_dur = 62_000_000  # the slow frame: 62 ms
        events.append(Event(t0, frame_dur, 0, 1, EVENT_GUEST_FRAME, f, 0, 0, 0))

        # Three submissions per guest frame, each with CPU prep and a GPU interval.
        for s in range(3):
            sub = f * 10 + s + 1
            prep_start = t0 + s * 2_000_000
            events.append(Event(prep_start, 1_500_000, 0, 1, EVENT_SUBMIT_PREP, f, sub, 0, 0))
            gpu_valid = not (f == 50 and s < 2)
            events.append(Event(prep_start + 1_000_000, 3_000_000 if gpu_valid else 0, 0, 3,
                                EVENT_GPU_BUSY, f, sub, 0, FLAG_GPU_VALID if gpu_valid else 0))

        if f == 120:
            # Synchronous pipeline creation on another thread, overlapping the frame.
            events.append(Event(t0 + 3_000_000, 22_000_000, 0, 2, EVENT_PSO_CREATE, f, 0, 0, FLAG_PSO_SYNC))
            events.append(Event(t0 + 10_000_000, 8_000_000, 0, 1, EVENT_FENCE_WAIT, f, 31, 0, 0))
            events.append(Event(t0 + 5_000_000, 6_000_000, 4 * 1024 * 1024, 4, EVENT_STREAM_READ, f, 0, 0, 0))
            # A second wait on the same thread that overlaps the first; the union must not double count it.
            events.append(Event(t0 + 12_000_000, 4_000_000, 0, 1, EVENT_FENCE_WAIT, f, 31, 0, 0))

        if f == 200:
            events.append(Event(t0 + 1_000_000, 0, 37, 5, EVENT_LOST, 0, 0, 0, 0))

        present_flags = FLAG_PRESENT_BLEND if f % 4 == 0 else 0
        events.append(Event(t0 + FRAME_NS - 2_000_000, 1_200_000, 0, 1, EVENT_PRESENT, f, 0, f, present_flags))
    return events


def main(argv: list[str]) -> int:
    if len(argv) != 2:
        print(__doc__)
        return 2
    out = Path(argv[1])
    write_capture(out, META, build_events())
    print(f"wrote synthetic capture: {out}")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
