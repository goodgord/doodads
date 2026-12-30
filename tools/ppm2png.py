#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Several 240x240 PPM screens side by side in one PNG, twice their size: ppm2png.py OUT.png A.ppm B.ppm ..."""
import sys, zlib, struct
P = [open(f, "rb").read()[15:] for f in sys.argv[2:]]
N, Z = len(P), 2
W, H = N * 240 * Z + (N - 1) * 12, 240 * Z
rows = b""
for y in range(240):
    r = b""
    for i, p in enumerate(P):
        if i: r += b"\x80" * 36
        for x in range(240): r += p[(y * 240 + x) * 3:(y * 240 + x) * 3 + 3] * Z
    rows += (b"\0" + r) * Z
c = lambda t, d: struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d))
open(sys.argv[1], "wb").write(b"\x89PNG\r\n\x1a\n" + c(b"IHDR", struct.pack(">IIBBBBB", W, H, 8, 2, 0, 0, 0)) + c(b"IDAT", zlib.compress(rows)) + c(b"IEND", b""))
