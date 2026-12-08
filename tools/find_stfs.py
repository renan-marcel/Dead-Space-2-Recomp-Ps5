#!/usr/bin/env python3
r"""find_stfs.py -- locate Dead Space 2 content packages for the PS5 build script.

    python tools/find_stfs.py media <default.xex>
        Print the disc's media ID (8 hex digits) from the XEX execution info.
    python tools/find_stfs.py packages <folder> --type B0000 [--media 68A257DF]
        Print every STFS package (LIVE/PIRS/CON) under <folder> for title 454108DF with the given
        content type, one path per NUL-terminated record. --media keeps only packages whose header
        media ID matches (a title update names the disc it patches there).

Content types: 000B0000 is a title update, 00000002 is marketplace content (DLC).
Exits 1 with a message on stderr when the input is not what it should be.
"""
from __future__ import annotations

import argparse
import os
import struct
import sys
from pathlib import Path

TITLE_ID = 0x454108DF
XEX_MAGIC = b"XEX2"
EXECUTION_INFO = 0x00040006
STFS_MAGICS = (b"LIVE", b"PIRS", b"CON ")


def fail(message: str) -> None:
    sys.exit(f"find_stfs: {message}")


def xex_media(path: Path) -> int:
    with open(path, "rb") as source:
        head = source.read(0x10000)
    if head[:4] != XEX_MAGIC or len(head) < 0x18:
        fail(f"not an XEX2 file: {path}")
    count = struct.unpack(">I", head[0x14:0x18])[0]
    for index in range(count):
        entry = 0x18 + index * 8
        if entry + 8 > len(head):
            break
        key, value = struct.unpack(">II", head[entry:entry + 8])
        if key != EXECUTION_INFO:
            continue
        if value + 16 > len(head):
            fail(f"execution info out of range in {path}")
        media, _, _, title = struct.unpack(">IIII", head[value:value + 16])
        if title != TITLE_ID:
            fail(f"{path} is title {title:08X}, not Dead Space 2 ({TITLE_ID:08X})")
        return media
    fail(f"no execution info in {path}")
    return 0


def stfs_header(path: Path) -> tuple[int, int, int] | None:
    """(content type, media ID, title ID) of an STFS package, or None for any other file."""
    try:
        with open(path, "rb") as source:
            head = source.read(0x364)
    except OSError:
        return None
    if len(head) < 0x364 or head[:4] not in STFS_MAGICS:
        return None
    content_type = struct.unpack(">I", head[0x344:0x348])[0]
    media = struct.unpack(">I", head[0x354:0x358])[0]
    title = struct.unpack(">I", head[0x360:0x364])[0]
    return content_type, media, title


def packages(root: Path, content_type: int, media: int | None) -> list[Path]:
    if not root.is_dir():
        fail(f"not a folder: {root}")
    found = []
    for folder, dirs, files in os.walk(root):
        dirs.sort()
        for name in sorted(files):
            path = Path(folder) / name
            header = stfs_header(path)
            if header is None:
                continue
            kind, package_media, title = header
            if title == TITLE_ID and kind == content_type and (media is None or package_media == media):
                found.append(path)
    return found


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    commands = parser.add_subparsers(dest="command", required=True)
    media_cmd = commands.add_parser("media")
    media_cmd.add_argument("xex", type=Path)
    package_cmd = commands.add_parser("packages")
    package_cmd.add_argument("folder", type=Path)
    package_cmd.add_argument("--type", required=True, type=lambda text: int(text, 16))
    package_cmd.add_argument("--media", type=lambda text: int(text, 16))
    args = parser.parse_args()

    if args.command == "media":
        print(f"{xex_media(args.xex):08X}")
    else:
        for path in packages(args.folder, args.type, args.media):
            sys.stdout.write(f"{path}\0")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
