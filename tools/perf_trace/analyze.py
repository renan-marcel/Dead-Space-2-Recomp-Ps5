"""Analyzer for DS2 per-frame performance captures (see format.py).

Usage:
  python analyze.py summary  <capture>
  python analyze.py worst    <capture> [count]
  python analyze.py explain  <capture> <guest_frame_id>
  python analyze.py perfetto <capture> <out.json>
  python analyze.py compare  <capture_a> <capture_b>

Rules:
  * Categories are summed as the union of their intervals inside the frame window, so overlapping
    events in different threads are not counted twice.
  * GPU time is shown separately: it runs on the device and is not wall time on the CPU.
  * A missing measurement is reported as missing, never as zero.
  * Frames whose window contains a LOST event are marked incomplete.
"""

from __future__ import annotations

import json
import math
import sys
from dataclasses import dataclass
from pathlib import Path

from format import (
    EVENT_ACQUIRE_WAIT, EVENT_MUTEX_WAIT,
    EVENT_FENCE_WAIT, EVENT_GPU_BUSY, EVENT_GUEST_FRAME, EVENT_LOST, EVENT_PRESENT,
    EVENT_PSO_CREATE, EVENT_SHADER_TRANSLATE, EVENT_STREAM_READ, EVENT_SUBMIT_PREP,
    FLAG_GPU_VALID, FLAG_PSO_PLACEHOLDER, FLAG_PSO_SYNC, FLAG_PRESENT_BLEND,
    Capture, Event, read_capture,
)

FRAME_60_MS = 1000.0 / 60.0
FRAME_30_MS = 1000.0 / 30.0

# Categories reported on the CPU side, in display order.
CPU_CATEGORIES = [
    (EVENT_PSO_CREATE, "pso_create"),
    (EVENT_SHADER_TRANSLATE, "shader_translate"),
    (EVENT_FENCE_WAIT, "fence_wait"),
    (EVENT_STREAM_READ, "stream_read"),
    (EVENT_SUBMIT_PREP, "submit_prep"),
    (EVENT_MUTEX_WAIT, "mutex_wait"),
    (EVENT_ACQUIRE_WAIT, "acquire_wait"),
    (EVENT_PRESENT, "present"),
]


def ms(ns: float) -> float:
    return ns / 1e6


def percentile(values: list[float], pct: float) -> float | None:
    """Nearest-rank percentile. Returns None for an empty list."""
    if not values:
        return None
    ordered = sorted(values)
    rank = max(1, math.ceil(pct / 100.0 * len(ordered)))
    return ordered[rank - 1]


def union_ns(intervals: list[tuple[int, int]]) -> int:
    total = 0
    cur_s = cur_e = None
    for s, e in sorted(intervals):
        if cur_e is None or s > cur_e:
            if cur_e is not None:
                total += cur_e - cur_s
            cur_s, cur_e = s, e
        else:
            cur_e = max(cur_e, e)
    if cur_e is not None:
        total += cur_e - cur_s
    return total


@dataclass
class FrameWindow:
    frame_id: int
    start_ns: int
    end_ns: int
    events: list[Event]  # events associated with this frame by guest_frame id

    @property
    def dur_ms(self) -> float:
        return ms(self.end_ns - self.start_ns)


def guest_frames(cap: Capture) -> list[FrameWindow]:
    frames = [e for e in cap.events if e.type == EVENT_GUEST_FRAME]
    frames.sort(key=lambda e: e.t_ns)
    out = []
    for f in frames:
        assoc = [e for e in cap.events
                 if e.guest_frame == f.guest_frame and e.type != EVENT_GUEST_FRAME and e.guest_frame != 0]
        out.append(FrameWindow(f.guest_frame, f.t_ns, f.end_ns, assoc))
    return out


def present_intervals_ms(cap: Capture) -> list[float]:
    starts = sorted(e.t_ns for e in cap.events if e.type == EVENT_PRESENT)
    return [ms(b - a) for a, b in zip(starts, starts[1:])]


def lost_count(cap: Capture) -> int:
    return sum(e.value for e in cap.events if e.type == EVENT_LOST)


def lost_in_window(cap: Capture, start_ns: int, end_ns: int) -> int:
    return sum(e.value for e in cap.events
               if e.type == EVENT_LOST and start_ns <= e.t_ns <= end_ns)


def summary(cap: Capture) -> dict:
    frames = guest_frames(cap)
    durs = [f.dur_ms for f in frames]
    pres = present_intervals_ms(cap)
    gpu = [e for e in cap.events if e.type == EVENT_GPU_BUSY]
    gpu_valid = [e for e in gpu if e.flags & FLAG_GPU_VALID]
    return {
        "meta": cap.meta,
        "guest_frames": len(frames),
        "guest_frame_ms": _stats(durs),
        "over_16_67_ms": sum(1 for d in durs if d > FRAME_60_MS),
        "over_33_33_ms": sum(1 for d in durs if d > FRAME_30_MS),
        "present_interval_ms": _stats(pres),
        "present_over_16_67_ms": sum(1 for d in pres if d > FRAME_60_MS),
        "present_over_33_33_ms": sum(1 for d in pres if d > FRAME_30_MS),
        "gpu_submissions": len(gpu),
        "gpu_timestamps_missing": len(gpu) - len(gpu_valid),
        "events_lost": lost_count(cap),
        "truncated_bytes": cap.truncated_bytes,
        "gaps": _gaps(cap, frames),
    }


def _stats(values: list[float]) -> dict:
    if not values:
        return {"count": 0}
    return {
        "count": len(values),
        "p50": round(percentile(values, 50), 3),
        "p95": round(percentile(values, 95), 3),
        "p99": round(percentile(values, 99), 3),
        "max": round(max(values), 3),
    }


def _gaps(cap: Capture, frames: list[FrameWindow]) -> list[str]:
    """Names the measurements that the capture does not have."""
    gaps = []
    if not frames:
        gaps.append("no GUEST_FRAME events: guest frame times are unavailable")
    if not any(e.type == EVENT_PRESENT for e in cap.events):
        gaps.append("no PRESENT events: presentation timing is unavailable")
    if not any(e.type == EVENT_GPU_BUSY for e in cap.events):
        gaps.append("no GPU_BUSY events: GPU time per submission is unavailable")
    if not any(e.type == EVENT_PSO_CREATE for e in cap.events):
        gaps.append("no PSO_CREATE events: pipeline creation cost is unknown (or none happened)")
    if not any(e.type == EVENT_STREAM_READ for e in cap.events):
        gaps.append("no STREAM_READ events: streaming reads are unknown (or none happened)")
    if cap.truncated_bytes:
        gaps.append(f"capture ends with {cap.truncated_bytes} partial bytes: last record dropped")
    return gaps


@dataclass
class FrameReport:
    frame_id: int
    dur_ms: float
    categories_ms: dict[str, float]
    gpu_ms: float | None
    gpu_missing: int
    pso_sync: int
    pso_placeholder: int
    stream_bytes: int
    lost: int
    unassociated_events: int
    gaps: list[str]


def report_frame(cap: Capture, fw: FrameWindow) -> FrameReport:
    by_type: dict[int, list[tuple[int, int]]] = {}
    for e in fw.events:
        by_type.setdefault(e.type, []).append((e.t_ns, e.end_ns))
    cats = {}
    for code, label in CPU_CATEGORIES:
        cats[label] = round(ms(union_ns(by_type.get(code, []))), 3)

    gpu_events = [e for e in fw.events if e.type == EVENT_GPU_BUSY]
    valid = [e for e in gpu_events if e.flags & FLAG_GPU_VALID]
    gpu_ms = round(ms(sum(e.dur_ns for e in valid)), 3) if gpu_events else None
    gaps = []
    if not gpu_events:
        gaps.append("GPU time not recorded for this frame")
    elif len(valid) < len(gpu_events):
        gaps.append(f"GPU timestamps missing for {len(gpu_events) - len(valid)} of {len(gpu_events)} submissions")

    pso = [e for e in fw.events if e.type == EVENT_PSO_CREATE]
    lost = lost_in_window(cap, fw.start_ns, fw.end_ns)
    if lost:
        gaps.append(f"{lost} events were dropped during this frame: the frame is incomplete")
    unassoc = sum(1 for e in cap.events
                  if e.guest_frame == 0 and fw.start_ns <= e.t_ns <= fw.end_ns
                  and e.type not in (EVENT_GUEST_FRAME, EVENT_LOST))

    return FrameReport(
        frame_id=fw.frame_id,
        dur_ms=round(fw.dur_ms, 3),
        categories_ms=cats,
        gpu_ms=gpu_ms,
        gpu_missing=len(gpu_events) - len(valid),
        pso_sync=sum(1 for e in pso if e.flags & FLAG_PSO_SYNC),
        pso_placeholder=sum(1 for e in pso if e.flags & FLAG_PSO_PLACEHOLDER),
        stream_bytes=sum(e.value for e in fw.events if e.type == EVENT_STREAM_READ),
        lost=lost,
        unassociated_events=unassoc,
        gaps=gaps,
    )


def worst(cap: Capture, count: int = 10) -> list[FrameReport]:
    reports = [report_frame(cap, f) for f in guest_frames(cap)]
    reports.sort(key=lambda r: r.dur_ms, reverse=True)
    return reports[:count]


def explain(cap: Capture, frame_id: int) -> list[str]:
    fw = next((f for f in guest_frames(cap) if f.frame_id == frame_id), None)
    if fw is None:
        return [f"guest frame {frame_id} is not in this capture"]
    r = report_frame(cap, fw)
    lines = [f"guest frame {frame_id}: {r.dur_ms} ms wall time"]
    dominant = max(r.categories_ms.items(), key=lambda kv: kv[1])
    if dominant[1] > 0:
        lines.append(f"largest CPU-side category: {dominant[0]} ({dominant[1]} ms, merged intervals)")
    else:
        lines.append("no CPU-side category was recorded inside this frame")
    for label, value in r.categories_ms.items():
        lines.append(f"  {label}: {value} ms")
    if r.pso_sync or r.pso_placeholder:
        lines.append(f"  pipelines: {r.pso_sync} synchronous, {r.pso_placeholder} placeholder draws")
    if r.stream_bytes:
        lines.append(f"  streamed bytes in frame: {r.stream_bytes}")
    if r.gpu_ms is not None:
        lines.append(f"  GPU busy (device time, not wall time): {r.gpu_ms} ms")
    lines.extend(f"  gap: {g}" for g in r.gaps)
    lines.extend(f"  gap: {g}" for g in cap_gaps_for_frame(cap, fw))
    if r.unassociated_events:
        lines.append(f"  {r.unassociated_events} events inside the window have no guest frame id")
    if r.lost:
        lines.append("  interpretation withheld: the window lost events")
    elif dominant[1] > 0:
        lines.append(f"  evidence: {dominant[0]} is the largest recorded CPU interval in this frame.")
    else:
        lines.append("  evidence: no recorded CPU interval explains this frame; the cause is in an unmeasured area.")
    return lines


def cap_gaps_for_frame(cap: Capture, fw: FrameWindow) -> list[str]:
    gaps = []
    if not any(e.type == EVENT_PRESENT and fw.start_ns <= e.t_ns <= fw.end_ns for e in cap.events):
        gaps.append("no PRESENT event inside this frame: presentation is unmeasured here")
    return gaps


def to_perfetto(cap: Capture) -> dict:
    """Chrome trace event format (opens in Perfetto). Times are microseconds."""
    trace = []
    for e in cap.events:
        if e.type == EVENT_GUEST_FRAME:
            name = f"guest frame {e.guest_frame}"
        elif e.type == EVENT_GPU_BUSY:
            name = f"gpu submission {e.submission}" + ("" if e.flags & FLAG_GPU_VALID else " (no timestamp)")
        else:
            name = e.name
        args = {"guest_frame": e.guest_frame, "submission": e.submission, "present": e.present,
                "value": e.value, "flags": e.flags}
        trace.append({
            "name": name,
            "cat": e.name,
            "ph": "X" if e.dur_ns > 0 else "i",
            "ts": e.t_ns / 1000.0,
            "dur": e.dur_ns / 1000.0,
            "pid": 1,
            "tid": e.thread,
            "args": args,
        })
    return {"traceEvents": trace, "displayTimeUnit": "ms", "metadata": cap.meta}


def compare(a: Capture, b: Capture) -> list[str]:
    lines = []
    keys = sorted(set(a.meta) | set(b.meta))
    for k in keys:
        if a.meta.get(k) != b.meta.get(k):
            lines.append(f"config differs: {k}: {a.meta.get(k)!r} -> {b.meta.get(k)!r}")
    sa, sb = summary(a), summary(b)
    for pct in ("p95", "p99"):
        va, vb = sa["guest_frame_ms"].get(pct), sb["guest_frame_ms"].get(pct)
        if va is not None and vb is not None:
            lines.append(f"guest frame {pct} ms: {va} -> {vb} ({round(vb - va, 3):+})")
    lines.append(f"frames over 16.67 ms: {sa['over_16_67_ms']} -> {sb['over_16_67_ms']}")
    lines.append(f"frames over 33.33 ms: {sa['over_33_33_ms']} -> {sb['over_33_33_ms']}")
    lines.append(f"events lost: {sa['events_lost']} -> {sb['events_lost']}")
    return lines


def _print_summary(s: dict) -> None:
    print(json.dumps(s, indent=2, ensure_ascii=False))


def main(argv: list[str]) -> int:
    if len(argv) < 3:
        print(__doc__)
        return 2
    cmd, path = argv[1], Path(argv[2])
    cap = read_capture(path)
    if cmd == "summary":
        _print_summary(summary(cap))
    elif cmd == "worst":
        count = int(argv[3]) if len(argv) > 3 else 10
        for r in worst(cap, count):
            print(f"frame {r.frame_id}: {r.dur_ms} ms | pso_sync={r.pso_sync} stream_bytes={r.stream_bytes} "
                  f"gpu_ms={r.gpu_ms} lost={r.lost} | " + ", ".join(f"{k}={v}" for k, v in r.categories_ms.items()))
            for g in r.gaps:
                print(f"    gap: {g}")
    elif cmd == "explain":
        for line in explain(cap, int(argv[3])):
            print(line)
    elif cmd == "perfetto":
        Path(argv[3]).write_text(json.dumps(to_perfetto(cap)), encoding="utf-8")
        print(f"wrote {argv[3]}")
    elif cmd == "compare":
        for line in compare(cap, read_capture(Path(argv[3]))):
            print(line)
    else:
        print(__doc__)
        return 2
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
