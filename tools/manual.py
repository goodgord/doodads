#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""The site's front page and the manual, each in one HTML file: manual.py SCREENS_DIR VERSION OUT_DIR
web/index.html and web/manual.html with the screens and lists that tools/manual.c took from the instrument."""
import base64, html, re, struct, sys, zlib
from pathlib import Path
import look
src, version, out = Path(sys.argv[1]), sys.argv[2], Path(sys.argv[3])
SHARED = {"filter", "envelope", "wobble", "space"}         # pages the manual explains once, for all but the first two doodads
# what some knobs do, where their titles do not say it
KNOBS = {
    "Thumper": "The drum and drum mix pages change one drum: the one you played last. The knobs on the drum page depend on the drum. "
               "On the kit page, tune shifts the whole kit by up to 12 semitones. On the finish page, random makes each hit a little different.",
    "Squelcher": "Env mod sets how far each note opens the filter. A note played while the last one is still held slides up or down to it.",
    "Tinkler": "Bright and edge make it harsher. Ratio changes the tuning inside the sound, from plain to bell-like.",
    "Stacker": "Voices sets how many copies of each note are stacked, up to seven. Detune and width spread them out.",
    "Sweeper": "Table chooses one of nine sets of shapes. Scan moves through the set.",
    "Swirler": "Each knob has eight settings. Stops and pedal choose the organ’s tone. Rotor and rate control the spinning speaker.",
    "Twanger": "Model chooses pluck, bow, reed, flute, bell or drum. The other three knobs shape it.",
    "Clanger": "Material chooses from nine, such as marimba, glass, gong and bowl. Exciter chooses how it is played: mallet, noise or bow.",
    "Crooner": "Model chooses vosim, vowel, choir or whisper. Vosim is an old way to imitate a voice.",
    "Fistful": "Chord chooses what each key plays. Set it to “in key” to get chords that fit the song’s key.",
}


def png(name):
    data = (src / f"{name}.ppm").read_bytes()[15:]
    colours = sorted({data[i:i + 3] for i in range(0, len(data), 3)})
    c = lambda t, d: struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d))
    if len(colours) <= 256:
        at = {k: i for i, k in enumerate(colours)}
        raw, kind, pal = b"".join(b"\0" + bytes(at[data[i:i + 3]] for i in range(y * 720, y * 720 + 720, 3)) for y in range(240)), 3, c(b"PLTE", b"".join(colours))
    else:
        raw, kind, pal = b"".join(b"\0" + data[y * 720:y * 720 + 720] for y in range(240)), 2, b""
    b = b"\x89PNG\r\n\x1a\n" + c(b"IHDR", struct.pack(">IIBBBBB", 240, 240, 8, kind, 0, 0, 0)) + pal + c(b"IDAT", zlib.compress(raw, 9)) + c(b"IEND", b"")
    return "data:image/png;base64," + base64.b64encode(b).decode()


def shot(name, words, alt=""):
    says = f"<figcaption>{words}</figcaption>" if words else ""
    return f'<figure><div class="shot"><img src="{png(name)}" alt="{html.escape(alt)}" width="240" height="240"></div>{says}</figure>'


def listed(words, last="or"):
    return ", ".join(words[:-1]) + f" {last} {words[-1]}"


doods, drums, titles = [], [], []
for line in (src / "lists.txt").read_text().splitlines():
    kind, *rest = line.split("\t")
    if kind == "doodad":
        doods.append({"title": rest[0], "sound": [], "style": [], "page": []})
    elif kind in ("sound", "style"):
        doods[-1][kind].append(rest[0])
    elif kind == "page":
        doods[-1]["page"].append((rest[0], [k for k in rest[1:] if k]))
    else:
        (drums if kind == "drum" else titles).append(rest[0])
ABOUT = {"Thumper": "Drums.", "Squelcher": "Acid bass. It plays one note at a time.", "Tinkler": "Bells and electric pianos.",
         "Stacker": "Big synth basses, leads and pads.", "Sweeper": "Sounds that change shape as they play.",
         "Swirler": "An organ with a spinning speaker.", "Twanger": "Plucked, bowed and blown sounds.",
         "Clanger": "Metal, glass and wood.", "Crooner": "Voices.", "Fistful": "A whole chord from every key."}
FULL = {"ltom": "low tom", "htom": "high tom", "open": "open hat", "fm": "FM", "accent de": "accent decay"}
cards, faces, styles = "", "", {}
for i, d in enumerate(doods):
    t = d["title"]
    own = [(p, k) for p, k in d["page"] if i < 2 or p not in SHARED]
    rows = "".join(f"<li>{p}: {', '.join(FULL.get(x, x) for x in k)}</li>" for p, k in own)
    cards += (f'<div class="dood">{shot(f"face{i}", "", t + "’s faceplate")}<div><h3>{t}</h3><p>{ABOUT[t]} {KNOBS[t]}</p>'
              f'<p><strong>{"Its pages" if i < 2 else "Its own pages" if len(own) > 1 else "Its own page"}</strong></p><ul class="list">{rows}</ul>'
              f'<p><strong>{len(d["sound"])} {"kits" if i == 0 else "sounds"}</strong><br>{", ".join(d["sound"])}</p></div></div>\n')
    faces += shot(f"face{i}", f"<strong>{t}</strong>{ABOUT[t]}", t + "’s faceplate") + "\n"
    styles.setdefault(tuple(d["style"]), []).append(t)
rows = "\n".join(f"<tr><td>{'The others' if len(who) > 2 else ', '.join(who)}</td><td>{', '.join(s)}</td></tr>" for s, who in sorted(styles.items(), key=lambda x: len(x[1]) > 2))
PARTS = {"LOOK": look.css(), "VERSION": version, "RELEASE": f"https://github.com/goodgord/doodads/releases/tag/v{version}", "DOODADS": cards, "FACES": faces,
         "STYLES": rows, "DRUMS": listed([FULL.get(x, x) for x in drums], "and"), "TITLES": listed(titles)}
ALT = {"songs": "Two songs on the shelf, shown as cassettes", "home": "The demo song: four doodads across, five scenes down", "write-beat": "A drum beat Doodads wrote",
       "record": "Recording a tune", "mixer": "The mixer, with four doodads", "two-scenes": "A song with a verse, and a chorus that plays twice"}
for name, to in (("index", out / "index.html"), ("manual", out / "manual/index.html")):
    page = (look.ROOT / f"web/{name}.html").read_text(encoding="utf-8")
    for key, val in PARTS.items():
        page = page.replace(f"@@{key}@@", val)
    page = re.sub(r"@@SHOT ([\w-]+)\|(.*?)@@", lambda m: shot(m[1], m[2], "The screen: " + m[2] if m[2] else ALT[m[1]]), page)
    if "@@" in re.sub(r"base64,[^\")]*", "", page):
        sys.exit(f"web/{name}.html has a part that was not filled in")
    if missing := set(re.findall(r'href="#([\w-]+)"', page)) - set(re.findall(r'id="([\w-]+)"', page)):
        sys.exit(f"web/{name}.html links to parts it does not have: {missing}")
    to.parent.mkdir(parents=True, exist_ok=True)
    to.write_text(page, encoding="utf-8")
    print(f"{to}: {len(page) // 1024} KB")
