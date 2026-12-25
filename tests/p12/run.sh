#!/bin/bash
# EA2OY fork: JTTY tests (codec, receiver, transmitter) on the PC, MSVC through tools/hostcc.bat.
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(cd "$HERE/../.." && pwd)"
D="$ROOT/mchf-eclipse/drivers/digimodes"
w() { cygpath -w "$1"; }
mkdir -p "$HERE/out"; cd "$HERE/out"
CC="cmd //c $(w "$ROOT/tools/hostcc.bat") -nologo -std:c11 -O2 -W3 -WX -D_CRT_SECURE_NO_WARNINGS -I$(w "$D/jtty")"
$CC "$(w "$HERE/test_codec.c")" "$(w "$D/jtty/jtty_codec.c")" -Fe:test_codec.exe
./test_codec.exe "$(w "$HERE/vectors")"
P5="$ROOT/tests/p5"; CM="$ROOT/mchf-eclipse/basesw/mcHF/Drivers/CMSIS"; F="$D/ftx"
TF="$CM/DSP_Lib/Source/TransformFunctions"
SRC=""
for f in "$HERE/test_rx.c" "$D/jtty/jtty.c" "$D/jtty/jtty_codec.c" "$F/ftx_sin.c" "$F/ft8lib/monitor.c" "$TF/arm_rfft_fast_f32.c" "$TF/arm_rfft_fast_init_f32.c" \
  "$TF/arm_cfft_f32.c" "$TF/arm_cfft_radix8_f32.c" "$CM/DSP_Lib/Source/CommonTables/arm_common_tables.c" "$P5/host_cmsis_shim.c"; do SRC="$SRC $(w "$f")"; done
cmd //c "$(w "$ROOT/tools/hostcc.bat")" -nologo -std:c11 -O2 -W3 -D_CRT_SECURE_NO_WARNINGS -wd4244 -wd4305 -wd4013 -wd4311 -wd4312 -wd4267 $JTTY_FLAGS \
  -D__CSMC__ -DARM_MATH_CM4 -D__CORE_CM4_H_GENERIC -D__CORE_CM4_H_DEPENDANT -FI "$(w "$P5/shim/host_cm_prelude.h")" \
  -I"$(w "$CM/Include")" -I"$(w "$D/jtty")" -I"$(w "$F")" $SRC -Fe:test_rx.exe
[ -n "$BUILD_ONLY" ] && exit 0
echo "--- signals made by WSJT-X"
./test_rx.exe wav $(for f in "$HERE"/vectors/*.wav; do w "$f"; done) > wav.txt; cat wav.txt
grep -v '^##' wav.txt | cut -c18- | sed 's/^ *//;s/ *$//' | sort > got.txt; sort "$HERE/expected.txt" | tr -d '\r' > want.txt
diff <(tr -d '\r' < got.txt) want.txt && echo "WSJT-X signals: PASSED" || { echo "WSJT-X signals: FAILED"; exit 1; }
echo "--- our transmitter in noise, and noise alone"
( ./test_rx.exe syn 20 400 40 "CQ EA2OY CQ" > s1 & ./test_rx.exe syn -5 2400 40 "K1ABC 599 012" > s2 & ./test_rx.exe syn -12 1500 100 "CQ EA2OY CQ" > s3 &
  ./test_rx.exe syn -8 900 40 "HOLA A TODOS, 73 DE EA2OY/P" > s4 & ./test_rx.exe noise 200 > s5 & wait )
cat s1 s2 s3 s4 s5
grep -q ' 40/40' s1 && grep -q ' 40/40' s2 && grep -qE ' (9[6-9]|100)/100' s3 && grep -qE ' (39|40)/40' s4 && grep -qE ' [01] false' s5 && echo "p12: ALL PASSED" || { echo "p12: FAILED"; exit 1; }
