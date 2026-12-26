#!/bin/sh
# EA2OY P15 host tests: fixes and additions of 2.9. The parts run at the same time. sh tests/p15/run.sh
HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(cd "$HERE/../.." && pwd)"
M="$ROOT/mchf-eclipse/drivers"
D="$M/digimodes"
W() { cygpath -w "$1"; }
t() { # name, sources... (options before them)
    n=$1; shift
    mkdir -p "$HERE/out/$n"
    ( cd "$HERE/out/$n" || exit 1
      cmd //c "$(W "$ROOT/tools/hostcc.bat")" -nologo -std:c11 -W3 -O2 -D_CRT_SECURE_NO_WARNINGS -DGFX_SIM "$@" -Fe:t.exe > build.log 2>&1 \
        && ./t.exe > run.log 2>&1; echo $? > rc ) &
    ALL="$ALL $n"
}
t qso -I"$(W "$D/ftx")" -I"$(W "$M/log")" -I"$(W "$M/timesync")" "$(W "$HERE/test_qso_limits.c")" "$(W "$D/ftx/ftx_qso.c")" "$(W "$M/log/log_util.c")"
t fax -I"$(W "$D/wefax")" "$(W "$HERE/test_fax_pulse.c")" "$(W "$D/wefax/wefax.c")" "$(W "$D/sstv/fm_demod.c")"
t navtex -I"$(W "$ROOT/tests/p9")" -I"$(W "$D/navtex")" -I"$(W "$D/common")" "$(W "$HERE/test_navtex_mid.c")" "$(W "$D/navtex/navtex.c")" "$(W "$D/common/digitext.c")"
wait
bad=0
for n in $ALL; do
    echo "== $n"; cat "$HERE/out/$n/run.log" 2>/dev/null || grep -aiE 'error|fatal' "$HERE/out/$n/build.log"
    grep -aiE 'warning C' "$HERE/out/$n/build.log"
    [ "$(cat "$HERE/out/$n/rc")" = 0 ] || { echo "== $n FAILED"; bad=1; }
done
exit $bad
