"""Binary capture format for the per-frame performance trace (version 1).

File layout (little-endian):
  header:  magic b"DS2PTRC1" (8 bytes), u32 version (=1), u32 record_size (=48),
           u32 meta_length, meta_length bytes of UTF-8 JSON (SDK sha, title build, config).
  records: fixed-size 48-byte records until end of file.

Record layout:
  u64 t_ns         monotonic CPU timestamp of the event start (or of the GPU interval start)
  u64 dur_ns       duration; 0 for point events
  u64 value        event payload: bytes for STREAM_READ, dropped count for LOST, else 0
  u32 thread       numeric thread id (names are resolved outside the hot path)
  u32 type         one of the EVENT_* codes below
  u32 guest_frame  guest frame id the event belongs to; 0 = unknown
  u32 submission   Vulkan submission id; 0 = unknown
  u32 present      present attempt id; 0 = unknown
  u32 flags        meaning depends on type (see FLAG_*)

A capture interrupted in the middle of a record keeps every complete record before it.
"""

from __future__ import annotations

import json
import struct
from dataclasses import dataclass, field
from pathlib import Path

MAGIC = b"DS2PTRC1"
VERSION = 1
# t_ns, dur_ns, value (3 x u64) then thread, type, guest_frame, submission, present, flags (6 x u32).
RECORD_FMT = "<QQQIIIIII"
RECORD_SIZE = 48
assert struct.calcsize(RECORD_FMT) == RECORD_SIZE

EVENT_GUEST_FRAME = 1      # dur = wall interval between consecutive guest swaps
EVENT_SUBMIT_PREP = 2      # CPU time preparing one Vulkan submission (draws, barriers)
EVENT_GPU_BUSY = 3         # GPU execution time of one submission (flags & FLAG_GPU_VALID)
EVENT_FENCE_WAIT = 4       # CPU waiting on a fence (flags & FLAG_WAIT_* gives the reason)
EVENT_PSO_CREATE = 5       # driver pipeline creation (flags & FLAG_PSO_SYNC, FLAG_PSO_PLACEHOLDER)
EVENT_SHADER_TRANSLATE = 6  # Xenos to SPIR-V translation
EVENT_STREAM_READ = 7     # file read for streaming (value = bytes read)
EVENT_PRESENT = 8         # time inside the present call (flags & FLAG_PRESENT_BLEND)
EVENT_LOST = 9            # events dropped by the producer (value = count, t_ns = first drop)
EVENT_MUTEX_WAIT = 10     # time waiting for a mutex taken by a streaming read
EVENT_ACQUIRE_WAIT = 11   # time inside vkAcquireNextImageKHR (swapchain image acquisition)

EVENT_NAMES = {
    EVENT_GUEST_FRAME: "guest_frame",
    EVENT_SUBMIT_PREP: "submit_prep",
    EVENT_GPU_BUSY: "gpu_busy",
    EVENT_FENCE_WAIT: "fence_wait",
    EVENT_PSO_CREATE: "pso_create",
    EVENT_SHADER_TRANSLATE: "shader_translate",
    EVENT_STREAM_READ: "stream_read",
    EVENT_PRESENT: "present",
    EVENT_LOST: "lost",
    EVENT_MUTEX_WAIT: "mutex_wait",
    EVENT_ACQUIRE_WAIT: "acquire_wait",
}

FLAG_GPU_VALID = 1 << 0          # GPU_BUSY carries a real timestamp pair
FLAG_PSO_SYNC = 1 << 0           # PSO_CREATE blocked the calling thread (not an async worker)
FLAG_PSO_PLACEHOLDER = 1 << 1    # PSO_CREATE: a placeholder was drawn while it was pending (not emitted yet)
FLAG_PRESENT_BLEND = 1 << 0      # PRESENT used an intermediate frame-blend image
FLAG_WAIT_BLOCKING = 1 << 0      # FENCE_WAIT: a blocking wait (not a poll)
FLAG_WAIT_FAILED = 1 << 1        # FENCE_WAIT: the wait returned an error


@dataclass
class Event:
    t_ns: int
    dur_ns: int
    value: int
    thread: int
    type: int
    guest_frame: int
    submission: int
    present: int
    flags: int

    @property
    def end_ns(self) -> int:
        return self.t_ns + self.dur_ns

    @property
    def name(self) -> str:
        return EVENT_NAMES.get(self.type, f"type_{self.type}")


@dataclass
class Capture:
    meta: dict = field(default_factory=dict)
    events: list[Event] = field(default_factory=list)
    truncated_bytes: int = 0  # trailing bytes that did not form a whole record


def encode_record(e: Event) -> bytes:
    return struct.pack(RECORD_FMT, e.t_ns, e.dur_ns, e.value, e.thread, e.type,
                       e.guest_frame, e.submission, e.present, e.flags)


def write_capture(path: Path, meta: dict, events: list[Event]) -> None:
    meta_bytes = json.dumps(meta, sort_keys=True).encode("utf-8")
    with open(path, "wb") as f:
        f.write(MAGIC)
        f.write(struct.pack("<III", VERSION, RECORD_SIZE, len(meta_bytes)))
        f.write(meta_bytes)
        for e in events:
            f.write(encode_record(e))


def read_capture(path: Path) -> Capture:
    data = Path(path).read_bytes()
    if len(data) < 20 or data[:8] != MAGIC:
        raise ValueError(f"{path}: not a DS2 perf trace (bad magic)")
    version, record_size, meta_len = struct.unpack_from("<III", data, 8)
    if version != VERSION:
        raise ValueError(f"{path}: unsupported version {version}")
    if record_size != RECORD_SIZE:
        raise ValueError(f"{path}: unexpected record size {record_size}")
    pos = 20
    if pos + meta_len > len(data):
        raise ValueError(f"{path}: header is truncated")
    meta = json.loads(data[pos:pos + meta_len].decode("utf-8"))
    pos += meta_len

    capture = Capture(meta=meta)
    body = data[pos:]
    whole = len(body) // RECORD_SIZE * RECORD_SIZE
    capture.truncated_bytes = len(body) - whole
    for off in range(0, whole, RECORD_SIZE):
        capture.events.append(Event(*struct.unpack_from(RECORD_FMT, body, off)))
    return capture
