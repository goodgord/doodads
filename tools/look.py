#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""The look the web pages share: web/look.css with the FM-1 screen's font, Terminus, as a web font made here from its bitmaps.
Each letter is traced round its pixels, so it is sharp at 16 pixels and at multiples of that. The web font has another name
because Terminus's licence keeps that one for the original."""
import base64, struct, sys, zlib
from pathlib import Path
ROOT = Path(__file__).resolve().parents[1]
WANT = [*range(32, 127), *range(0xA0, 0x100), 0x2013, 0x2014, 0x2018, 0x2019, 0x201C, 0x201D, 0x2026, 0x2192]
U = 64                                                     # font units a pixel: 16 pixels are 1024


def bitmaps(path):
    out, code, rows = {}, 0, None
    for line in path.read_text().splitlines():
        if line.startswith("ENCODING"):
            code = int(line.split()[1])
        elif line == "BITMAP":
            rows = []
        elif line == "ENDCHAR":
            out[code], rows = rows, None
        elif rows is not None:
            rows.append(int(line, 16))
    return out


def outline(rows):
    """the pixels' edges joined into loops: the outside clockwise, holes the other way"""
    on = {(x, 11 - y) for y, r in enumerate(rows) for x in range(8) if r & 128 >> x}      # (y up, from the baseline)
    edges = {}
    for x, y in on:
        for a, b, beside in (((x, y), (x, y + 1), (x - 1, y)), ((x, y + 1), (x + 1, y + 1), (x, y + 1)),
                             ((x + 1, y + 1), (x + 1, y), (x + 1, y)), ((x + 1, y), (x, y), (x, y - 1))):
            if beside not in on:
                edges.setdefault(a, []).append(b)
    loops = []
    while edges:
        start = p = min(edges)
        d, loop = None, []
        while True:
            nexts = edges[p]
            # where two pixels meet at a corner only, turn right: each stays its own shape
            q = next((n for n in nexts if d and (n[0] - p[0], n[1] - p[1]) == (d[1], -d[0])), nexts[0])
            nexts.remove(q)
            if not nexts:
                del edges[p]
            nd = (q[0] - p[0], q[1] - p[1])
            if nd != d:
                loop.append(p)
            d, p = nd, q
            if p == start:
                break
        first = (loop[1][0] - loop[0][0], loop[1][1] - loop[0][1])
        if first[0] * d[1] == first[1] * d[0] and len(loop) > 4:                          # it began in the middle of a side
            loop.pop(0)
        loops.append(loop)
    return loops


def glyph(loops):
    if not loops:
        return b""
    pts = [(x * U, y * U) for l in loops for x, y in l]
    xs, ys = [p[0] for p in pts], [p[1] for p in pts]
    out = struct.pack(">hhhhh", len(loops), min(xs), min(ys), max(xs), max(ys))
    n = -1
    for l in loops:
        n += len(l)
        out += struct.pack(">H", n)
    out += struct.pack(">H", 0) + b"\1" * len(pts)
    for v in (xs, ys):
        out += b"".join(struct.pack(">h", b - a) for a, b in zip([0, *v], v))
    return out + b"\0" * (-len(out) % 4)


def woff(path, bold):
    maps = bitmaps(path)
    codes = [c for c in WANT if c in maps]
    shapes = [outline([0] * 2 + [255] * 10 + [0] * 4)] + [outline(maps[c]) for c in codes]
    glyphs = [glyph(s) for s in shapes]
    n, loca = len(glyphs), [0]
    for g in glyphs:
        loca.append(loca[-1] + len(g))
    seg = [(c, c, (i + 1 - c) & 0xFFFF) for i, c in enumerate(codes)] + [(0xFFFF, 0xFFFF, 1)]
    k = len(seg)
    p2 = 1 << k.bit_length() - 1
    sub = struct.pack(">HHHH", k * 2, p2 * 2, p2.bit_length() - 1, (k - p2) * 2)
    sub += b"".join(struct.pack(">H", s[1]) for s in seg) + b"\0\0" + b"".join(struct.pack(">H", s[0]) for s in seg)
    sub += b"".join(struct.pack(">H", s[2]) for s in seg) + b"\0\0" * k
    cmap = struct.pack(">HHHHI", 0, 1, 3, 1, 12) + struct.pack(">HHH", 4, len(sub) + 6, 0) + sub
    style, up, down = ("Bold", 12 * U, 4 * U) if bold else ("Regular", 12 * U, 4 * U)
    words = {0: "Copyright (C) 2020 Dimitar Toshkov Zhekov. Outlines made from his bitmap font for Doodads.", 1: "Doodads Screen", 2: style,
             3: "Doodads Screen " + style, 4: "Doodads Screen " + style, 5: "Version 1.0", 6: "DoodadsScreen-" + style,
             13: "Licensed under the SIL Open Font License, Version 1.1", 14: "https://openfontlicense.org"}
    recs, text = b"", b""
    for i, w in words.items():
        b = w.encode("utf-16-be")
        recs, text = recs + struct.pack(">HHHHHH", 3, 1, 0x409, i, len(b), len(text)), text + b
    head = struct.pack(">IIIIHHQQhhhhHHhhh", 0x10000, 0x10000, 0, 0x5F0F3CF5, 0b1011, 16 * U, 3786912000, 3786912000,
                       0, -down, 8 * U, up, int(bold), 8, 2, 1, 0)
    most = lambda f: max(f(s) for s in shapes)
    t = {
        b"OS/2": struct.pack(">HhHHHhhhhhhhhhhh10sIIII4sHHHhhhHHIIhhHHH", 4, 8 * U, 700 if bold else 400, 5, 0, 512, 512, 0, 128, 512, 512, 0, 384, U,
                             5 * U, 0, bytes(10), 3, 0, 0, 0, b"DOOD", 0x20 if bold else 0x40, min(codes), max(codes), up, -down, 0, up, down, 1, 0,
                             7 * U, 10 * U, 0, 32, 1),
        b"cmap": cmap, b"glyf": b"".join(glyphs), b"head": head,
        b"hhea": struct.pack(">IhhhHhhhhhhhhhhhH", 0x10000, up, -down, 0, 8 * U, 0, 0, 8 * U, 1, 0, 0, 0, 0, 0, 0, 0, n),
        b"hmtx": b"".join(struct.pack(">Hh", 8 * U, min((x for l in s for x, _ in l), default=0) * U) for s in shapes),
        b"loca": struct.pack(f">{n + 1}I", *loca),
        b"maxp": struct.pack(">IHHHHHHHHHHHHHH", 0x10000, n, most(lambda s: sum(map(len, s))), most(len), 0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0),
        b"name": struct.pack(">HHH", 0, len(words), 6 + len(recs)) + recs + text,
        b"post": struct.pack(">IIhhIIIII", 0x30000, 0, -U, U, 1, 0, 0, 0, 0),
    }
    def check(b):
        b += b"\0" * (-len(b) % 4)
        return sum(struct.unpack(f">{len(b) // 4}I", b)) & 0xFFFFFFFF
    m = len(t)
    p2 = 1 << m.bit_length() - 1
    sfnt, at = struct.pack(">IHHHH", 0x10000, m, p2 * 16, p2.bit_length() - 1, (m - p2) * 16), 12 + 16 * m
    size = at
    for tag, b in t.items():
        sfnt += tag + struct.pack(">III", check(b), size, len(b))
        size += len(b) + -len(b) % 4
    whole = (0xB1B0AFBA - (check(sfnt) + sum(map(check, t.values())))) & 0xFFFFFFFF
    dirs, body, off = b"", b"", 44 + 20 * m
    for tag, b in t.items():
        c = check(b)
        if tag == b"head":
            b = b[:8] + struct.pack(">I", whole) + b[12:]
        z = min(zlib.compress(b, 9), b, key=len)
        dirs += tag + struct.pack(">IIII", off + len(body), len(z), len(b), c)
        body += z + b"\0" * (-len(z) % 4)
    return struct.pack(">4sIIHHIHHIIIII", b"wOFF", 0x10000, 44 + len(dirs) + len(body), m, 0, size, 1, 0, 0, 0, 0, 0, 0) + dirs + body


def css():
    faces = ""
    for f, w in (("ter-u16n.bdf", 400), ("ter-u16b.bdf", 700)):
        b = base64.b64encode(woff(ROOT / "vendor/terminus" / f, w == 700)).decode()
        faces += f'@font-face {{ font-family: "Doodads Screen"; font-weight: {w}; src: url(data:font/woff;base64,{b}) format("woff"); }}\n'
    return faces + (ROOT / "web/look.css").read_text()


if __name__ == "__main__":
    sys.stdout.write(css())
