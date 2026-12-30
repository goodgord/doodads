#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""fm1-base's web installer for one Doodads release: tools/fm1_installer.py BASE APP PACKAGE.fwsc VERSION OUT_DIR.
The page is fm1-base's web/installer.html with its scripts and the release put in, as its tools/make_site.py does. That one
also wants a manual, a front page and a browser emulator. The offer to replace the bootloader is left out: Doodads does not
need it."""
import json, re, shutil, sys
from pathlib import Path
base, app, pkg, version, out = Path(sys.argv[1]), Path(sys.argv[2]), Path(sys.argv[3]), sys.argv[4], Path(sys.argv[5])
sys.path.insert(0, str(base.resolve() / "tools"))
from make_site import product_of, read_conf, strip_module  # noqa: E402

conf = read_conf(app / "fm1.toml")
raw = pkg.read_bytes()
product = product_of(raw)
if not re.fullmatch(re.escape(conf["id_prefix"]) + r"\d{6}", product) or b"FELUCCA-LOADER-1" not in raw:
    sys.exit(f"{pkg}: not a release of Doodads ({product})")
web = base / "web"
for d in ("install", "firmware"):
    (out / d).mkdir(parents=True, exist_ok=True)
shutil.copy(pkg, out / "firmware" / pkg.name)
lib = "\n".join(strip_module((web / f).read_text(encoding="utf-8")) for f in ("fm1ports.js", "fm1pkg.js", "fm1ota.js"))
meta = json.dumps({"version": version, "product": product, "pkg": "../firmware/" + pkg.name, "backup": False, "res": None, "boot": None})
html = (web / "installer.html").read_text(encoding="utf-8")
for key, val in (("RES", "{{NAME}}'s data"), ("RES_JA", "{{NAME}} のデータ"), ("NAME", "Doodads"), ("REPO", conf["repo"]),
                 ("REPO_SHORT", conf["repo"].removeprefix("https://")), ("LICENSE", conf["licence"]), ("CREDITS", "")):
    html = html.replace("{{" + key + "}}", val)
for mark, val in (("/*LIB*/", lib), ("/*META*/", meta), ("/*APP*/", "null")):
    if html.count(mark) != 1:
        sys.exit(f"web/installer.html must contain {mark} once")
    html = html.replace(mark, val)
(out / "install" / "index.html").write_text(html, encoding="utf-8")
print(f"{out}/install/index.html: {product}, {len(raw)} bytes")
