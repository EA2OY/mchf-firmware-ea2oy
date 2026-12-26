# build_sstv_ref.sh - our SSTV modulator against the independent encoder of tests/p8. Usage: sh tests/p5/build_sstv_ref.sh
set -e
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
SS="$ROOT/mchf-eclipse/drivers/digimodes/sstv"; T="$ROOT/tests/p5"; OUT="$T/out/ref"; mkdir -p "$OUT"
w() { cygpath -w "$1"; }
cmd //c "$(w "$ROOT/tools/hostcc.bat")" -nologo -std:c11 -W3 -O2 -D_CRT_SECURE_NO_WARNINGS -wd4244 -wd4305 -I "$(w "$SS")" \
  "$(w "$T/sstv_tx_vs_ref.c")" "$(w "$ROOT/tests/p8/enc.c")" "$(w "$SS/sstv_tx.c")" "$(w "$SS/sstv.c")" \
  "$(w "$SS/sstv_modes.c")" "$(w "$SS/fm_demod.c")" "$(w "$SS/fskid.c")" -Fo:"$(w "$OUT")\\" -Fe:"$(w "$OUT/sstv_tx_vs_ref.exe")"
"$OUT/sstv_tx_vs_ref.exe"
