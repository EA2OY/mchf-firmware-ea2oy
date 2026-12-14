#!/bin/sh
# P7 host tests (MSVC). Usage: sh tests/p7/run_tests.sh   (from anywhere; python -I used for golden data)
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(cd "$HERE/../.." && pwd)"
LOGD="$ROOT/mchf-eclipse/drivers/log"
python -I "$HERE/gen_golden.py" > "$HERE/golden.h"
mkdir -p "$HERE/out"
cd "$HERE/out"
HC="$(cygpath -w "$ROOT/tools/hostcc.bat")"
cmd //c "$HC" -nologo -std:c11 -W3 -DQSOLOG_HOST_TEST -D_CRT_SECURE_NO_WARNINGS -I"$(cygpath -w "$LOGD")" -I"$(cygpath -w "$HERE")" \
  "$(cygpath -w "$HERE/test_p7.c")" "$(cygpath -w "$LOGD/qso_log.c")" "$(cygpath -w "$LOGD/log_storage.c")" \
  "$(cygpath -w "$LOGD/log_util.c")" "$(cygpath -w "$LOGD/adif.c")" "$(cygpath -w "$LOGD/log_cat.c")" \
  "$(cygpath -w "$LOGD/log_fs.c")" "$(cygpath -w "$LOGD/log_usb.c")" -Fe:test_p7.exe
cd "$HERE"
out/test_p7.exe
