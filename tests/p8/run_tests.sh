#!/bin/sh
# EA2OY P8 host tests (MSVC). Usage: sh tests/p8/run_tests.sh [sstv|forced|wefax|vis|bmp|all] [mode]
# "all" runs the parts at the same time, six at once.
HERE="$(cd "$(dirname "$0")/../.." && pwd)"
D="$HERE/mchf-eclipse/drivers/digimodes"
T="$HERE/tests/p8"
mkdir -p "$T/out" "$T/build"
cd "$T" || exit 1
cmd //c "$(cygpath -w "$HERE/tools/hostcc.bat")" -nologo -std:c11 -W3 -O2 -D_CRT_SECURE_NO_WARNINGS \
  -I"$(cygpath -w "$D/sstv")" -I"$(cygpath -w "$D/wefax")" \
  test_main.c enc.c "$(cygpath -w "$D/sstv/sstv.c")" "$(cygpath -w "$D/sstv/sstv_modes.c")" \
  "$(cygpath -w "$D/sstv/fm_demod.c")" "$(cygpath -w "$D/sstv/fskid.c")" "$(cygpath -w "$D/sstv/bmp_stream.c")" \
  "$(cygpath -w "$D/wefax/wefax.c")" -Fo:build/ -Fe:build/test_main.exe || exit 2
if [ "${1:-all}" = all ]; then
  rm -f build/part_*.log
  for p in "sstv 14" "sstv 13" "sstv 12" "sstv 11" "sstv 10" "sstv 9" "sstv 7" "sstv 2" "sstv 4" "sstv 6" "sstv 1" "sstv 8" "sstv 5" "sstv 3" "sstv 0" forced vis wefax bmp; do echo "$p"; done \
    | xargs -P 6 -I{} sh -c 'set -- {}; ./build/test_main.exe "$@" > "build/part_$1$2.log" 2>&1 || echo "PART $* FAILED" >> "build/part_$1$2.log"'
  cat build/part_*.log
  rc=0; grep -q "FAILED" build/part_*.log && rc=1
  [ "$(cat build/part_*.log | grep -c 'ALL PASSED')" = 19 ] || rc=1
else
  ./build/test_main.exe "$1" $2
  rc=$?
fi
python -I ppm2png.py out >/dev/null 2>&1
exit $rc
