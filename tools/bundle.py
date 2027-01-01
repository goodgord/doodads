#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""The page, the worklet and the program in one HTML file: bundle.py APP.wasm WEB_DIR OUT.html"""
import base64, json, pathlib, sys
import look
wasm, web, out = map(pathlib.Path, sys.argv[1:])
js = json.dumps((web / "worklet.js").read_text()).replace("</", "<\\/")
page = (web / "play.html").read_text().replace("@@LOOK@@", look.css()).replace("@@WORKLET@@", js).replace("@@WASM@@", base64.b64encode(wasm.read_bytes()).decode())
out.parent.mkdir(parents=True, exist_ok=True)
out.write_text(page)
