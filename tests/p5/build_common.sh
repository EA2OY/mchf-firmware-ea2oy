# sourced by run_tests.sh: common host build settings (EA2OY P5)
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
T="$ROOT/tests/p5"
FT="$ROOT/mchf-eclipse/drivers/digimodes/ftx"
CM="$ROOT/mchf-eclipse/basesw/mcHF/Drivers/CMSIS"
UP="$ROOT/../third_party/ft8_lib"
OUT="$T/out"
mkdir -p "$OUT"
# CMSIS-DSP C sources: the SAME FFT code as the firmware (only arm_bitreversal_32 is C instead of .S)
CMSIS_SRC="$CM/DSP_Lib/Source/TransformFunctions/arm_rfft_fast_f32.c $CM/DSP_Lib/Source/TransformFunctions/arm_rfft_fast_init_f32.c $CM/DSP_Lib/Source/TransformFunctions/arm_cfft_f32.c $CM/DSP_Lib/Source/TransformFunctions/arm_cfft_radix8_f32.c $CM/DSP_Lib/Source/CommonTables/arm_common_tables.c $T/host_cmsis_shim.c"
LIB_SRC="$FT/ft8lib/monitor.c $FT/ft8lib/decode.c $FT/ft8lib/ldpc.c $FT/ft8lib/constants.c $FT/ft8lib/crc.c $FT/ft8lib/encode.c $FT/ft8lib/message.c $FT/ft8lib/text.c"
CMSIS_FLAGS="-D__CSMC__ -DARM_MATH_CM4 -D__CORE_CM4_H_GENERIC -D__CORE_CM4_H_DEPENDANT -FI $(cygpath -w $T/shim/host_cm_prelude.h) -I $CM/Include"
HOSTFLAGS="-nologo -std:c11 -W3 -O2 -D_CRT_SECURE_NO_WARNINGS -wd4267 -wd4244 -wd4996 -wd4305 -wd4090 -wd4013 -wd4311 -wd4312"
hc() { cmd //c "$(cygpath -w "$ROOT/tools/hostcc.bat")" "$@"; }
