#!/usr/bin/env python3
"""Convert combined Pixl.js Intel HEX to the 512 KiB internal flash image."""
import argparse
from pathlib import Path
import struct

SIZE = 0x80000

def convert(text: str) -> bytes:
    image = bytearray(b"\xff" * SIZE)
    base = 0
    ended = False
    for line_no, line in enumerate(text.splitlines(), 1):
        line = line.strip()
        if not line:
            continue
        if ended or not line.startswith(":"):
            raise ValueError(f"Unexpected record at line {line_no}")
        rec = bytes.fromhex(line[1:])
        if len(rec) < 5 or len(rec) != rec[0] + 5 or sum(rec) & 255:
            raise ValueError(f"Invalid record at line {line_no}")
        address = int.from_bytes(rec[1:3], "big")
        kind, data = rec[3], rec[4:-1]
        if kind == 0:
            start = base + address
            end = start + len(data)
            if end <= SIZE:
                image[start:end] = data
            elif start >= 0x10001000 and end <= 0x10002000:
                # UICR is not part of the internal flash image.
                pass
            else:
                raise ValueError(f"Unexpected address {start:#x}")
        elif kind == 1 and not data and address == 0:
            ended = True
        elif kind in (2, 4) and len(data) == 2 and address == 0:
            base = int.from_bytes(data, "big") << (4 if kind == 2 else 16)
        elif kind in (3, 5) and len(data) == 4 and address == 0:
            pass
        else:
            raise ValueError(f"Unsupported record type {kind} at line {line_no}")
    if not ended:
        raise ValueError("Missing EOF record")
    sp, pc = struct.unpack_from("<II", image)
    if not (0x20000000 < sp <= 0x20010000 and pc & 1 and (pc & ~1) < SIZE):
        raise ValueError("No valid MBR/reset vector: use pixljs_all.hex, not application-only HEX")
    return bytes(image)

if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("hex", type=Path)
    parser.add_argument("bin", type=Path)
    args = parser.parse_args()
    args.bin.write_bytes(convert(args.hex.read_text(encoding="ascii")))
