#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-only
#   ./build.sh test    build for this computer and run the tests
#   ./build.sh web     build the browser version: dist/doodads.html, one file
#   ./build.sh manual  make the manual: dist/manual/index.html, with screens taken from the instrument
#   ./build.sh play    serve it on this computer only, at http://localhost:8137/doodads.html
#   ./build.sh fm1     build for the FM-1 (README.md says what it needs)
#   ./build.sh fm1 0.2  the same as version 0.2, with a page to install it from, in dist/
#   ./build.sh fm1install  show the whole site on this computer only, at http://localhost:8138/install/
#   ./build.sh release 0.2  the files for that version's GitHub release: build/release
#   ./build.sh fm1sim  run that build in fm1-base's simulator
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
    if [ -d .toolchain/fm1-base ]; then                    # the FM-1's store, with power cuts
        cc -g -O1 -fsanitize=undefined,address -Wall -Wextra -Werror -DPLAT_HOST -Icore -Ifm1 -I.toolchain/fm1-base/include tests/store_test.c fm1/store.c core/song.c -o build/store_test
        for i in 1 2 3 4; do build/store_test $i & done > build/power.log; wait; tail -8 build/power.log; ! grep -q FAILED build/power.log
    fi
    # LOOM-8's code shifts negative numbers left on purpose (fastmath.h, inlined into sound.c too)
    VENDOR="-fno-sanitize=shift"
    compile build/host cc -O2 -g -ffp-contract=off -fsanitize=undefined,address -fno-sanitize-recover=undefined
    cc -O2 -g -fsanitize=undefined,address -Wall -Wextra $INC tests/test.c build/host/*.o -o build/test -lm
    cc -O2 -g -fsanitize=undefined,address -Wall -Wextra $INC tests/cores_test.c build/host/*.o -o build/cores_test -lm
    build/cores_test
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
manual)
    M=build/manual; mkdir -p $M/o; rm -f $M/*.ppm
    compile $M/o cc -O2 -ffp-contract=off
    cc -O2 -Wall -Wextra $INC tools/manual.c $M/o/*.o -o $M/manual -lm
    $M/manual $M
    python3 tools/manual.py $M "${2:-0.2}" dist/manual/index.html ;;
fm1|fm1sim)
    # the FM-1 build and its simulator, on fm1-base in .toolchain/ (README.md). The compiler sees only a copy of the sources
    T=build/fm1/$1; mkdir -p "$T"
    [ -d "$T/base" ] || cp -R .toolchain/fm1-base "$T/base"
    for d in core vendor tools; do rm -rf "${T:?}/$d"; cp -R "$d" "$T/$d"; done
    mkdir -p "$T/fm1"; cp -R fm1/. "$T/fm1/"
    export JIELI_TOOLCHAIN="$PWD/.toolchain/jieli/toolchain"
    [ ! -d .toolchain/ac79-sdk ] || export AC79_SDK="$PWD/.toolchain/ac79-sdk"      # with it, a file to install is made too
    if [ "$1" = fm1sim ]; then
        python3 tools/fm1_build.py "$T/base" "$T/fm1" --no-ble --host
        pids=(); for t in fm1/tests/*.txt; do n=$(basename "$t" .txt); mkdir -p "build/fm1/runs/$n"; "$T/fm1/build/host/"doodads*_host "$t" "build/fm1/runs/$n" > "build/fm1/runs/$n.log" 2>&1 & pids+=($!); done
        ok=0; for p in "${pids[@]}"; do wait "$p" || ok=1; done
        grep -h "FAIL" build/fm1/runs/*.log || true; echo "simulator tests: $([ $ok = 0 ] && echo passed || echo failed)"; exit $ok
    fi
    if [ -z "${2:-}" ]; then python3 tools/fm1_build.py "$T/base" "$T/fm1" --no-ble; exit; fi
    python3 tools/fm1_build.py "$T/base" "$T/fm1" --no-ble --release "$2"      # a version to install, and its page
    pkg=$(ls "$T/fm1/build/"doodads*"-$2.fwsc")
    python3 tools/fm1_installer.py .toolchain/fm1-base "$T/fm1" "$pkg" "$2" dist
    echo "Now run ./build.sh fm1install" ;;
release)
    # the install file from dist/, its checksum, and all of its source: Doodads, and the fm1-base it was built on
    v=${2:?which version?}; R=build/release; S="doodads-$v-source"
    rm -rf "$R"; mkdir -p "$R/$S/fm1-base"
    cp "dist/firmware/doodads-$v.fwsc" "$R/"
    git ls-files -co --exclude-standard | tar -cf - -T - | tar -xf - -C "$R/$S"
    (cd .toolchain/fm1-base; [ -z "$(git status --porcelain)" ] || { echo "fm1-base has been changed"; exit 1; }
     git ls-files --recurse-submodules | tar -cf - -T -) | tar -xf - -C "$R/$S/fm1-base"
    { echo "Doodads $v was built with fm1-base $(git -C .toolchain/fm1-base rev-parse HEAD)"
      echo "and felucca-bsp $(git -C .toolchain/fm1-base/bsp rev-parse HEAD). Both are in fm1-base/."
      echo; echo "To build it: mkdir .toolchain && mv fm1-base .toolchain/, add the compiler and JieLi's three files as README.md"
      echo "says, then run ./build.sh fm1 $v"; } > "$R/$S/BUILD.txt"
    tar -czf "$R/$S.tar.gz" -C "$R" "$S"; rm -rf "${R:?}/$S"
    (cd "$R" && shasum -a 256 doodads-* > SHA256SUMS && cat SHA256SUMS) ;;
fm1install)
    rm -rf build/site; cp -R dist build/site; mv build/site/doodads.html build/site/index.html      # as .github/workflows/pages.yml does
    echo "Open http://localhost:8138/install/ in Chrome (Control-C stops it)"
    exec python3 -m http.server 8138 --bind 127.0.0.1 --directory build/site ;;
play)
    [ -f dist/doodads.html ] || "$0" web
    echo "Open http://localhost:8137/doodads.html (Control-C stops it)"
    exec python3 -m http.server 8137 --bind 127.0.0.1 --directory dist ;;
*) sed -n 3,13p "$0"; exit 2 ;;
esac
