#!/bin/sh
# EA2OY P4 host tests. Run from anywhere: sh tests/p4/run_tests.sh
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(cd "$HERE/../.." && pwd)"
TS="$ROOT/mchf-eclipse/drivers/timesync"
OUT="$HERE/build"
mkdir -p "$OUT"
cd "$OUT"
cmd //c "$(cygpath -w "$ROOT/tools/hostcc.bat")" -nologo -std:c11 -W3 -O2 -DTIMESYNC_HOST_TEST \
  -DTSIG_PROP_DELAY_RWM_MS=0 -DTSIG_PROP_DELAY_WWV_MS=0 \
  -I"$(cygpath -w "$TS")" \
  "$(cygpath -w "$HERE/test_p4.c")" \
  "$(cygpath -w "$TS/timesync.c")" "$(cygpath -w "$TS/timesync_util.c")" "$(cygpath -w "$TS/timesync_dt.c")" \
  "$(cygpath -w "$TS/timesync_store.c")" "$(cygpath -w "$TS/timesync_wizard.c")" "$(cygpath -w "$TS/tsig_detect.c")" \
  -Fe:test_p4.exe
./test_p4.exe

# TX slot parity of FT8/FT4/FT2 (header-only helper of ftx.h against the exact slot index)
FT="$ROOT/mchf-eclipse/drivers/digimodes/ftx"
cmd //c "$(cygpath -w "$ROOT/tools/hostcc.bat")" -nologo -std:c11 -W3 -O2 \
  -I"$(cygpath -w "$TS")" -I"$(cygpath -w "$FT")" "$(cygpath -w "$HERE/test_slot_parity.c")" \
  "$(cygpath -w "$TS/timesync_util.c")" -Fe:test_slot_parity.exe
./test_slot_parity.exe
