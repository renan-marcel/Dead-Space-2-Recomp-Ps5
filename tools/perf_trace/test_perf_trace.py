"""Host tests for the perf trace format and analyzer. Run: python3 -m unittest -v test_perf_trace"""

from __future__ import annotations

import tempfile
import unittest
from pathlib import Path

import analyze
import format as fmt
import synth


def _capture(events: list[fmt.Event], meta: dict | None = None) -> fmt.Capture:
    return fmt.Capture(meta=meta or {}, events=events)


def _frame(fid: int, t0: int, dur: int) -> fmt.Event:
    return fmt.Event(t0, dur, 0, 1, fmt.EVENT_GUEST_FRAME, fid, 0, 0, 0)


class PercentileAndUnionTests(unittest.TestCase):
    def test_nearest_rank_percentiles(self):
        values = [float(v) for v in range(1, 101)]
        self.assertEqual(analyze.percentile(values, 50), 50.0)
        self.assertEqual(analyze.percentile(values, 95), 95.0)
        self.assertEqual(analyze.percentile(values, 99), 99.0)
        self.assertIsNone(analyze.percentile([], 50))

    def test_union_merges_overlaps_so_nothing_is_counted_twice(self):
        # [0,10] and [5,15] overlap: union is 15, not 20. [20,25] is separate.
        self.assertEqual(analyze.union_ns([(0, 10), (5, 15), (20, 25)]), 20)
        self.assertEqual(analyze.union_ns([]), 0)


class FormatTests(unittest.TestCase):
    def test_round_trip_keeps_every_field(self):
        events = [
            fmt.Event(1, 2, 3, 4, fmt.EVENT_STREAM_READ, 5, 6, 7, 8),
            fmt.Event(9, 0, 0, 1, fmt.EVENT_LOST, 0, 0, 0, 0),
        ]
        with tempfile.TemporaryDirectory() as d:
            path = Path(d) / "c.ds2trace"
            fmt.write_capture(path, {"sdk_sha": "abc"}, events)
            cap = fmt.read_capture(path)
        self.assertEqual(cap.meta, {"sdk_sha": "abc"})
        self.assertEqual(cap.events, events)
        self.assertEqual(cap.truncated_bytes, 0)

    def test_truncated_tail_keeps_complete_records_and_reports_bytes(self):
        events = [fmt.Event(i, 0, 0, 1, fmt.EVENT_LOST, 0, 0, 0, 0) for i in range(3)]
        with tempfile.TemporaryDirectory() as d:
            path = Path(d) / "c.ds2trace"
            fmt.write_capture(path, {}, events)
            data = path.read_bytes()
            path.write_bytes(data[:-10])  # cut the last record in half
            cap = fmt.read_capture(path)
        self.assertEqual(len(cap.events), 2)
        self.assertEqual(cap.truncated_bytes, fmt.RECORD_SIZE - 10)

    def test_bad_magic_is_rejected(self):
        with tempfile.TemporaryDirectory() as d:
            path = Path(d) / "bad.ds2trace"
            path.write_bytes(b"NOTATRACE" + b"\0" * 32)
            with self.assertRaises(ValueError):
                fmt.read_capture(path)


class AnalyzerTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.cap = _capture(synth.build_events(), synth.META)

    def test_worst_frame_is_the_synthetic_slow_frame(self):
        worst = analyze.worst(self.cap, 1)[0]
        self.assertEqual(worst.frame_id, 120)
        self.assertEqual(worst.dur_ms, 62.0)
        self.assertEqual(worst.pso_sync, 1)
        self.assertEqual(worst.stream_bytes, 4 * 1024 * 1024)

    def test_overlapping_waits_are_merged_in_the_frame_report(self):
        frame = next(f for f in analyze.guest_frames(self.cap) if f.frame_id == 120)
        report = analyze.report_frame(self.cap, frame)
        # Waits: [10,18] and [12,16] ms relative to frame start: union is 8 ms, not 12.
        self.assertEqual(report.categories_ms["fence_wait"], 8.0)
        self.assertEqual(report.categories_ms["pso_create"], 22.0)

    def test_explain_names_the_largest_recorded_interval(self):
        lines = analyze.explain(self.cap, 120)
        joined = "\n".join(lines)
        self.assertIn("largest CPU-side category: pso_create", joined)
        self.assertIn("pipelines: 1 synchronous", joined)

    def test_missing_gpu_timestamps_are_reported_not_counted_as_zero(self):
        report = analyze.report_frame(self.cap, next(f for f in analyze.guest_frames(self.cap) if f.frame_id == 50))
        self.assertEqual(report.gpu_missing, 2)
        self.assertAlmostEqual(report.gpu_ms, 3.0)  # only the one valid 3 ms submission
        self.assertTrue(any("GPU timestamps missing for 2 of 3" in g for g in report.gaps))

    def test_dropped_events_mark_the_frame_incomplete_and_withhold_interpretation(self):
        report = analyze.report_frame(self.cap, next(f for f in analyze.guest_frames(self.cap) if f.frame_id == 200))
        self.assertEqual(report.lost, 37)
        self.assertTrue(any("frame is incomplete" in g for g in report.gaps))
        self.assertIn("interpretation withheld", "\n".join(analyze.explain(self.cap, 200)))

    def test_summary_counts_frames_over_budget_and_lost_events(self):
        s = analyze.summary(self.cap)
        self.assertEqual(s["guest_frames"], synth.FRAMES)
        self.assertEqual(s["over_16_67_ms"], 1)  # only frame 120 exceeds 16.67 ms in this scenario
        self.assertEqual(s["events_lost"], 37)
        self.assertEqual(s["gpu_timestamps_missing"], 2)

    def test_present_intervals_are_reported_as_call_intervals(self):
        s = analyze.summary(self.cap)
        self.assertEqual(s["present_interval_ms"]["count"], synth.FRAMES - 1)
        self.assertIn("present_interval_ms", s)  # named as a call interval, not as screen time

    def test_missing_measurements_are_listed_as_gaps(self):
        cap = _capture([_frame(1, 0, 16_000_000)], {})
        s = analyze.summary(cap)
        joined = " | ".join(s["gaps"])
        self.assertIn("no GPU_BUSY events", joined)
        self.assertIn("no PRESENT events", joined)
        self.assertIn("no STREAM_READ events", joined)

    def test_perfetto_export_has_threads_and_complete_events(self):
        trace = analyze.to_perfetto(self.cap)
        self.assertTrue(trace["traceEvents"])
        slow = [e for e in trace["traceEvents"] if e["name"] == "guest frame 120"]
        self.assertEqual(len(slow), 1)
        self.assertEqual(slow[0]["ph"], "X")
        self.assertEqual(slow[0]["dur"], 62000.0)  # microseconds
        self.assertTrue(any(e["tid"] == 2 for e in trace["traceEvents"]))

    def test_compare_reports_config_differences(self):
        other_meta = dict(synth.META, caches="warm", frame_blend=True)
        other = _capture(synth.build_events(), other_meta)
        lines = analyze.compare(self.cap, other)
        self.assertTrue(any("caches: 'cold' -> 'warm'" in l for l in lines))
        self.assertTrue(any("frame_blend: False -> True" in l for l in lines))


if __name__ == "__main__":
    unittest.main()
