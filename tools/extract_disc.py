#!/usr/bin/env python3
"""Extract a whole Xbox 360 disc image (XDVDFS game partition) into a folder.

usage: python tools/extract_disc.py <disc.iso> <out_dir>

Same partition and directory rules as tools/extract_xex.py: game partition at one of the known
offsets, volume descriptor "MICROSOFT*XBOX*MEDIA" at sector 32 of the partition, and a
little-endian binary-tree directory per folder. Every file is written with its own size checked.
Names that could escape out_dir are refused. Prints EXTRACT_DISC_OK <files> <bytes>.
"""
from __future__ import annotations

import struct
import sys
from pathlib import Path

SECTOR = 2048
OFFSETS = (0x00000000, 0x0000FB20, 0x00020600, 0x02080000, 0x0FD90000)
MAGIC = b"MICROSOFT*XBOX*MEDIA"
ATTR_DIRECTORY = 0x10


def find_root(f) -> tuple[int, int, int]:
    for off in OFFSETS:
        f.seek(off + 32 * SECTOR)
        hdr = f.read(28)
        if hdr[:20] == MAGIC:
            sector, size = struct.unpack_from("<II", hdr, 20)
            return off, sector, size
    raise SystemExit("EXTRACT_DISC_FAIL no XDVDFS volume descriptor at any known partition offset")


def read_table(f, game_off: int, sector: int, size: int) -> bytes:
    f.seek(game_off + sector * SECTOR)
    return f.read(size)


def entries(table: bytes):
    """Yield (name, sector, size, is_dir) for every entry of one directory table."""
    seen = set()
    stack = [0]
    while stack:
        node = stack.pop()
        pos = node * 4
        if pos in seen or pos + 14 > len(table):
            continue
        seen.add(pos)
        left, right, sec, size, attr, nlen = struct.unpack_from("<HHIIBB", table, pos)
        if left == 0xFFFF and right == 0xFFFF:
            continue
        name = table[pos + 14:pos + 14 + nlen].decode("ascii", "replace")
        yield name, sec, size, bool(attr & ATTR_DIRECTORY)
        for child in (left, right):
            if child not in (0, 0xFFFF):
                stack.append(child)


def safe_name(name: str) -> bool:
    return bool(name) and name not in (".", "..") and not any(c in name for c in '/\\:*?"<>|')


def extract_dir(f, game_off, sector, size, out: Path, stats: list) -> None:
    out.mkdir(parents=True, exist_ok=True)
    table = read_table(f, game_off, sector, size)
    for name, sec, length, is_dir in entries(table):
        if not safe_name(name):
            raise SystemExit(f"EXTRACT_DISC_FAIL refusing unsafe name {name!r}")
        target = out / name
        if is_dir:
            extract_dir(f, game_off, sec, length, target, stats)
            continue
        f.seek(game_off + sec * SECTOR)
        data = f.read(length)
        if len(data) != length:
            raise SystemExit(f"EXTRACT_DISC_FAIL short read for {name}")
        target.write_bytes(data)
        if target.stat().st_size != length:
            raise SystemExit(f"EXTRACT_DISC_FAIL size mismatch for {name}")
        stats[0] += 1
        stats[1] += length


def main() -> int:
    if len(sys.argv) != 3:
        print(__doc__)
        return 1
    iso, out = Path(sys.argv[1]), Path(sys.argv[2])
    stats = [0, 0]
    with iso.open("rb") as f:
        game_off, rsec, rsize = find_root(f)
        extract_dir(f, game_off, rsec, rsize, out, stats)
    print("EXTRACT_DISC_OK", stats[0], stats[1], f"partition=0x{game_off:X}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
