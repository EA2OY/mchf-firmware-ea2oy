# build_sstv_dbg.sh — sstv_probe.exe + instrumented COPY of sstv.c (sstv_dbg.c,
# -DSSTV_DBG). The real RX sources are untouched; this copy exists only for
# diagnosing the loopback. Uso: sh tests/p5/build_sstv_dbg.sh
set -e
ROOT="C:/Users/Jesus/Documents/mchf-firmware-ea2oy/UHSDR"
T="$ROOT/tests/p5"
SS="$ROOT/mchf-eclipse/drivers/digimodes/sstv"
OUT="$T/out"
mkdir -p "$OUT"
T_W=$(cygpath -w "$T"); SS_W=$(cygpath -w "$SS"); OUT_W=$(cygpath -w "$OUT")
HOSTCC="C:/Users/Jesus/Documents/mchf-firmware-ea2oy/UHSDR/tools/hostcc.bat"
to_win() { local out=""; for p in "$@"; do out="$out $(cygpath -w "$p")"; done; echo "$out"; }
SRC_W=$(to_win "$T/sstv_dbg.c" "$SS/sstv_modes.c" "$SS/fm_demod.c" "$SS/fskid.c" "$SS/sstv_tx.c")
"$HOSTCC" -nologo -std:c11 -W3 -O2 -DSSTV_DBG -DSSTV_TXDBG -D_CRT_SECURE_NO_WARNINGS -D_USE_MATH_DEFINES -wd4267 -wd4244 -wd4996 -wd4305 \
  -I "$SS_W" -I "$T_W" "$@" "$T_W\\sstv_probe.c" $SRC_W -Fo:"$OUT_W\\" -Fe:"$OUT_W\\sstv_dbg.exe"
ls -la "$OUT/sstv_dbg.exe"