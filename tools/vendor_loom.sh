#!/bin/bash
# Copy LOOM-8's sound code (unmodified) and its generated tables into vendor/loom.
#   tools/vendor_loom.sh PATH/TO/fm1-loom      (a clone with its submodules)
set -euo pipefail
L=$(cd "$1" && pwd); cd "$(dirname "$0")/.."; V=$PWD/vendor/loom
mkdir -p "$V/app/seq" "$V/include" "$V/gen"
cp -R "$L/app/dsp" "$V/app/"
cp "$L/app/seq/chords.h" "$V/app/seq/"
cp "$L/app/names.h" "$L/app/diag.h" "$L/app/sfz.h" "$V/app/"
cp "$L/base/include/fastmath.h" "$V/include/"
cp "$L/LICENSE" "$L/COPYING" "$L/LICENSING.md" "$V/"
(cd "$L"
 for g in wavetables samples presets kits; do python3 "tools/gen_$g.py" "$V/gen/$g.h" >/dev/null; done)
git -C "$L" log -1 --format='LOOM-8 %H (%cs), https://github.com/charlesvestal/fm1-loom' > "$V/VERSION"
cat "$V/VERSION"
