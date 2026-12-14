#!/bin/sh
# EA2OY P8 host tests (MSVC). Usage: sh tests/p8/run_tests.sh [sstv|wefax|vis|bmp|all] [mode]
HERE="$(cd "$(dirname "$0")/../.." && pwd)"
D="$HERE/mchf-eclipse/drivers/digimodes"
T="$HERE/tests/p8"
mkdir -p "$T/out" "$T/build"
cd "$T" || exit 1
cmd //c "$(cygpath -w "$HERE/tools/hostcc.bat")" -nologo -std:c11 -W3 -O2 -D_CRT_SECURE_NO_WARNINGS \
  -I"$(cygpath -w "$D/sstv")" -I"$(cygpath -w "$D/wefax")" \
  test_main.c enc.c "$(cygpath -w "$D/sstv/sstv.c")" "$(cygpath -w "$D/sstv/sstv_modes.c")" \
  "$(cygpath -w "$D/sstv/fm_demod.c")" "$(cygpath -w "$D/sstv/bmp_stream.c")" \
  "$(cygpath -w "$D/wefax/wefax.c")" -Fo:build/ -Fe:build/test_main.exe || exit 2
./build/test_main.exe "${1:-all}" $2
rc=$?
python -I ppm2png.py out >/dev/null 2>&1
exit $rc
