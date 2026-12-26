# build_sstv_stream.sh — compila sstv_tx_stream_loopback.exe (BMP -> FatFs shim
# -> sstv_tx_feed streaming -> ring -> 48k ISR -> RX real, loopback en PC).
# Misma estructura que build_sstv_tx.sh (MSVC via hostcc.bat). No necesita CMSIS.
# Uso: cd UHSDR && sh tests/p5/build_sstv_stream.sh
set -e
ROOT="C:/Users/Jesus/Documents/mchf-firmware-ea2oy/UHSDR"
T="$ROOT/tests/p5"
SS="$ROOT/mchf-eclipse/drivers/digimodes/sstv"
SH="$T/shim_sstvtx"
OUT="$T/out"; OBJ="$OUT/obj_stream"; mkdir -p "$OBJ"
mkdir -p "$OUT"

T_W=$(cygpath -w "$T"); SS_W=$(cygpath -w "$SS"); SH_W=$(cygpath -w "$SH"); OUT_W=$(cygpath -w "$OUT")
HOSTCC="C:/Users/Jesus/Documents/mchf-firmware-ea2oy/UHSDR/tools/hostcc.bat"

to_win() { local out=""; for p in "$@"; do out="$out $(cygpath -w "$p")"; done; echo "$out"; }
SRC_W=$(to_win "$SS/sstv.c" "$SS/sstv_modes.c" "$SS/fm_demod.c" "$SS/fskid.c" "$SS/sstv_tx.c" \
                "$SS/sstv_tx_feed.c" "$SH/ff_stub.c")

"$HOSTCC" -nologo -std:c11 -W3 -O2 -D_CRT_SECURE_NO_WARNINGS -D_USE_MATH_DEFINES -wd4267 -wd4244 -wd4996 -wd4305 -wd4090 -wd4013 -wd4311 -wd4312 \
  -I "$SH_W" -I "$SS_W" \
  "$@" \
  "$T_W\\sstv_tx_stream_loopback.c" $SRC_W -Fo:"$(cygpath -w "$OBJ")\\" -Fe:"$OUT_W\\sstv_tx_stream_loopback.exe"
ls -la "$OUT/sstv_tx_stream_loopback.exe"
