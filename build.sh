#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-only
#   ./build.sh test    build for this computer and run the tests
#   ./build.sh web     build the browser version: dist/doodads.html, one file
#   ./build.sh play    serve it on this computer only, at http://localhost:8137/doodads.html
# The browser build needs clang with a wasm32 target (Apple's has one) and a wasm linker. Rust's linker does; set WASM_LD
# to use another.
set -euo pipefail
cd "$(dirname "$0")"
mkdir -p build/host build/web dist
python3 tools/gen_font.py build/font.h
INC="-DPLAT_HOST -Icore -Ibuild -Ivendor/loom/app/dsp -Ivendor/loom/app -Ivendor/loom/include -Ivendor/loom/gen"
DSP="synth drumline digisophie sample fx efx bass303 d909"
OURS="song write shelf player sound gfx face app"
compile() {   # compile OUTDIR FLAGS...
    local out=$1 pids=() p; shift
    for f in $DSP; do "$@" ${VENDOR:-} -std=c99 $INC -c "vendor/loom/app/dsp/$f.c" -o "$out/$f.o" & pids+=($!); done
    for f in $OURS; do "$@" -std=c11 -Wall -Wextra -Werror $INC $([ $f = sound ] && echo ${VENDOR:-}) -c "core/$f.c" -o "$out/_$f.o" & pids+=($!); done
    for p in "${pids[@]}"; do wait "$p"; done
}
case "${1:-}" in
test)
    # LOOM-8's code shifts negative numbers left on purpose (fastmath.h, inlined into sound.c too)
    VENDOR="-fno-sanitize=shift"
    compile build/host cc -O2 -g -ffp-contract=off -fsanitize=undefined,address -fno-sanitize-recover=undefined
    cc -O2 -g -fsanitize=undefined,address -Wall -Wextra $INC tests/test.c build/host/*.o -o build/test -lm
    pids=(); for t in logic store screen write mixer heard1 heard2 heard3 sound demo; do build/test $t > "build/$t.log" 2>&1 & pids+=($!); done
    ok=0; for p in "${pids[@]}"; do wait "$p" || ok=1; done
    for t in logic store screen write mixer heard1 heard2 heard3 sound demo; do echo "== $t"; tail -40 "build/$t.log"; done
    exit $ok ;;
web)
    LD=${WASM_LD:-}
    [ -n "$LD" ] || LD=$(command -v wasm-ld || ls "${RUSTUP_HOME:-$HOME/.rustup}"/toolchains/*/lib/rustlib/*/bin/gcc-ld/wasm-ld 2>/dev/null | head -1)
    compile build/web clang --target=wasm32 -O2 -ffp-contract=off -nostdlibinc -Iweb/libc -mbulk-memory
    clang --target=wasm32 -O2 -nostdlibinc -Iweb/libc -mbulk-memory -fno-builtin -Wall -Wextra -Werror $INC -c web/web.c -o build/web/_web.o
    "$LD" --no-entry --gc-sections --export-dynamic -z stack-size=262144 build/web/*.o -o build/doodads.wasm
    python3 tools/bundle.py build/doodads.wasm web dist/doodads.html
    ls -l build/doodads.wasm dist/doodads.html ;;
play)
    [ -f dist/doodads.html ] || "$0" web
    echo "Open http://localhost:8137/doodads.html (Control-C stops it)"
    exec python3 -m http.server 8137 --bind 127.0.0.1 --directory dist ;;
*) sed -n 3,7p "$0"; exit 2 ;;
esac
