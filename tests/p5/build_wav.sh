# build_wav.sh — compila wav_decode.exe (EA2OY P5) con rutas Windows nativas (MSVC via hostcc.bat).
# Uso: sh tests/p5/build_wav.sh [flags-extra...]  p.ej.  sh tests/p5/build_wav.sh -DFTX_MAX_CANDIDATES=280
set -e
ROOT="C:/Users/Jesus/Documents/mchf-firmware-ea2oy/UHSDR"
T="$ROOT/tests/p5"
FT="$ROOT/mchf-eclipse/drivers/digimodes/ftx"
CM="$ROOT/mchf-eclipse/basesw/mcHF/Drivers/CMSIS"
OUT="$T/out"
mkdir -p "$OUT"

T_W=$(cygpath -w "$T"); FT_W=$(cygpath -w "$FT"); CM_W=$(cygpath -w "$CM"); OUT_W=$(cygpath -w "$OUT")
HOSTCC="C:/Users/Jesus/Documents/mchf-firmware-ea2oy/UHSDR/tools/hostcc.bat"

CMSIS_SRC="$CM/DSP_Lib/Source/TransformFunctions/arm_rfft_fast_f32.c $CM/DSP_Lib/Source/TransformFunctions/arm_rfft_fast_init_f32.c $CM/DSP_Lib/Source/TransformFunctions/arm_cfft_f32.c $CM/DSP_Lib/Source/TransformFunctions/arm_cfft_radix8_f32.c $CM/DSP_Lib/Source/CommonTables/arm_common_tables.c $T/host_cmsis_shim.c"
LIB_SRC="$FT/ft8lib/monitor.c $FT/ft8lib/decode.c $FT/ft8lib/ldpc.c $FT/ft8lib/constants.c $FT/ft8lib/crc.c $FT/ft8lib/encode.c $FT/ft8lib/message.c $FT/ft8lib/text.c"
FTX_SRC="$FT/ftx.c $FT/ftx_tx.c $FT/ftx_msg.c $FT/ftx_sin.c"

# convierte todas las rutas a Windows
to_win() { local out=""; for p in "$@"; do out="$out $(cygpath -w "$p")"; done; echo "$out"; }
CMSIS_W=$(to_win $CMSIS_SRC); LIB_W=$(to_win $LIB_SRC); FTX_W=$(to_win $FTX_SRC)

"$HOSTCC" -nologo -std:c11 -W3 -O2 -D_CRT_SECURE_NO_WARNINGS -wd4267 -wd4244 -wd4996 -wd4305 -wd4090 -wd4013 -wd4311 -wd4312 \
  -D__CSMC__ -DARM_MATH_CM4 -D__CORE_CM4_H_GENERIC -D__CORE_CM4_H_DEPENDANT \
  -FI "$T_W\\shim\\host_cm_prelude.h" -I "$CM_W\\Include" -I "$FT_W" -I "$FT_W\\ft8lib" \
  "$@" \
  "$T_W\\test_wav.c" $FTX_W $LIB_W $CMSIS_W -Fo:"$OUT_W\\" -Fe:${EXE_NAME:-wav_decode}.exe
ls -la "$OUT/${EXE_NAME:-wav_decode}.exe"
