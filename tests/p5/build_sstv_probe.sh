# build_sstv_probe.sh — compila sstv_probe.exe (diagnóstico RX, mismo patrón).
set -e
ROOT="C:/Users/Jesus/Documents/mchf-firmware-ea2oy/UHSDR"
T="$ROOT/tests/p5"
SS="$ROOT/mchf-eclipse/drivers/digimodes/sstv"
OUT="$T/out"
mkdir -p "$OUT"
T_W=$(cygpath -w "$T"); SS_W=$(cygpath -w "$SS"); OUT_W=$(cygpath -w "$OUT")
HOSTCC="C:/Users/Jesus/Documents/mchf-firmware-ea2oy/UHSDR/tools/hostcc.bat"
to_win() { local out=""; for p in "$@"; do out="$out $(cygpath -w "$p")"; done; echo "$out"; }
SRC_W=$(to_win "$SS/sstv.c" "$SS/sstv_modes.c" "$SS/fm_demod.c" "$SS/fskid.c" "$SS/sstv_tx.c")
"$HOSTCC" -nologo -std:c11 -W3 -O2 -D_CRT_SECURE_NO_WARNINGS -D_USE_MATH_DEFINES -wd4267 -wd4244 -wd4996 -wd4305 \
  -I "$SS_W" "$@" "$T_W\\sstv_probe.c" $SRC_W -Fo:"$OUT_W\\" -Fe:"$OUT_W\\sstv_probe.exe"
ls -la "$OUT/sstv_probe.exe"