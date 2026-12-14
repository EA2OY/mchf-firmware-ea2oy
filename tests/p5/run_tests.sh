#!/bin/sh
set -e
. "$(dirname "$0")/build_common.sh"

FTX_SRC="$FT/ftx.c $FT/ftx_tx.c $FT/ftx_msg.c $FT/ftx_sin.c"

echo "=== 1. Building and running test_fft ==="
cd "$OUT"
hc $HOSTFLAGS $CMSIS_FLAGS -I "$FT/ft8lib" "$T/test_fft.c" $LIB_SRC $CMSIS_SRC -Fo:"$(cygpath -w "$OUT")\\" -Fe:test_fft.exe 2>&1 | grep -v "^[a-z_0-9]*\.c$" || true
./test_fft.exe

echo "=== 2. Building and running test_ftx (unit + TX/RX roundtrip + slices) ==="
hc $HOSTFLAGS $CMSIS_FLAGS -I "$FT" -I "$FT/ft8lib" "$T/test_ftx.c" $FTX_SRC $LIB_SRC $CMSIS_SRC -Fo:"$(cygpath -w "$OUT")\\" -Fe:test_ftx.exe 2>&1 | grep -v "^[a-z_0-9]*\.c$" || true
./test_ftx.exe

echo "=== 3. Building wav_decode ==="
hc $HOSTFLAGS $CMSIS_FLAGS -I "$FT" -I "$FT/ft8lib" "$T/test_wav.c" $FTX_SRC $LIB_SRC $CMSIS_SRC -Fo:"$(cygpath -w "$OUT")\\" -Fe:wav_decode.exe 2>&1 | grep -v "^[a-z_0-9]*\.c$" || true

echo "=== 4. Running WAV benchmark vs WSJT-X reference ==="
python "$T/eval_wavs.py" "$OUT/wav_decode.exe" "$UP/test/wav"
