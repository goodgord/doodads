#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""fm1-base's tools/build.py for Doodads: tools/fm1_build.py BASE APP [its options].
Without JieLi's three SDK files it still compiles, links and checks everything, and stops before making a package to install.
Without Pillow the platform's own screens use fm1-base's Terminus, which does not need it."""
import os, sys, types
base, app, rest = os.path.abspath(sys.argv[1]), os.path.abspath(sys.argv[2]), sys.argv[3:]
os.environ["X0X_FONTSET"] = "terminus"
os.environ["PYTHONPATH"] = os.path.join(os.path.dirname(os.path.abspath(__file__)), "nopil")
path = os.path.join(base, "tools", "build.py")
sys.path.insert(0, os.path.dirname(path))
src = open(path).read()
if "--host" not in rest and not os.environ.get("AC79_SDK"):
    a = src.index("SDK_SHA256 = {")
    src = src[:a] + "SDK_SHA256 = {" + src[src.index("\n}", a):]
sys.argv = ["build.py", app, *rest]
m = types.ModuleType("__main__"); m.__file__ = path; sys.modules["__main__"] = m
exec(compile(src, path, "exec"), m.__dict__)
