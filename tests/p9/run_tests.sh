#!/bin/sh
# EA2OY P9 host tests. Run from anywhere:  sh tests/p9/run_tests.sh [quick]
# Needs the MSVC wrapper tools/hostcc.bat (see tools/). Exit code != 0 if a test fails.
HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(cd "$HERE/../.." && pwd)"
D="$ROOT/mchf-eclipse/drivers/digimodes"
OUT="$HERE/out"
mkdir -p "$OUT"
CC="cmd //c $(cygpath -w "$ROOT/tools/hostcc.bat")"
cd "$OUT" || exit 1
rc=0
build() { # name sources...
    n=$1; shift
    $CC -nologo -std:c11 -W3 -O2 "$@" -Fe:$n.exe -Fo:./ > $n.build.log 2>&1 || { echo "BUILD FAILED: $n"; cat $n.build.log; rc=1; return 1; }
    grep -i "warning" $n.build.log | grep -v "^cl " | head
    return 0
}
W() { cygpath -w "$1"; }
build test_digitext "$(W $HERE/test_digitext.c)" "$(W $D/common/digitext.c)" && ./test_digitext.exe || rc=1
build test_cw -DCW2_TEST_HOOKS "$(W $HERE/test_cw.c)" "$(W $D/common/digitext.c)" "$(W $D/cw2/cw2.c)" && ./test_cw.exe "$@" || rc=1
build test_navtex "$(W $HERE/test_navtex.c)" "$(W $D/common/digitext.c)" "$(W $D/navtex/navtex.c)" && ./test_navtex.exe || rc=1
build test_psk_afc "$(W $HERE/test_psk_afc.c)" "$(W $D/common/digitext.c)" "$(W $D/common/psk_afc.c)" && ./test_psk_afc.exe || rc=1
build test_digitext_view "$(W $HERE/test_digitext_view.c)" "$(W $D/common/digitext.c)" "$(W $D/common/digitext_view.c)" "$(W $D/navtex/navtex_msg.c)" "$(W $D/common/psk_afc.c)" "$(W $D/cw2/cw2.c)" "$(W $D/navtex/navtex.c)" && ./test_digitext_view.exe || rc=1
exit $rc
