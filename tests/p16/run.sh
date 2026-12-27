#!/bin/sh
# EA2OY P16: the whole interface on the PC. sh tests/p16/run.sh build | shots|touch|keys [scene]
HERE="$(cd "$(dirname "$0")" && pwd)"; ROOT="$(cd "$HERE/../.." && pwd)"; D="$ROOT/mchf-eclipse/drivers"
W() { cygpath -w "$1"; }
mkdir -p "$HERE/out"; cd "$HERE/out" || exit 1
if [ "${1:-build}" = build ]; then
    CM="$ROOT/mchf-eclipse/basesw/mcHF/Drivers/CMSIS"; DSP="$CM/DSP_Lib/Source"
    { for x in -nologo -MP6 -MD -std:c11 -W3 -O1 -D_CRT_SECURE_NO_WARNINGS -DGFX_SIM -DQSOLOG_HOST_TEST -DTIMESYNC_HOST_TEST -DP9_HOST_TEST \
        -DUSE_USBDRIVE -D__CSMC__ -DARM_MATH_CM4 -D__CORE_CM4_H_GENERIC -D__CORE_CM4_H_DEPENDANT -wd4267 -wd4244 -wd4305 -wd4090 -wd4146 -wd5287; do echo "$x"; done
      echo "-FI\"$(W "$ROOT/tests/p5/shim/host_cm_prelude.h")\""
      for i in "$HERE" "$HERE/stub" "$ROOT/sim" "$ROOT/mchf-eclipse/hardware" "$CM/Include" "$D/usb/host/fenix" "$D/ui/v2" "$D/ui/encoder" "$D/timesync" "$D/log" "$D/contest" "$D/memories" \
        "$D"/digimodes/* "$D/digimodes/ftx/ft8lib"; do echo "-I\"$(W "$i")\""; done
      for f in "$HERE"/*.c "$ROOT/sim/lcd_sim.c" "$ROOT/tests/p5/host_cmsis_shim.c" "$D/usb/host/fenix/usb_kbd.c" \
        "$DSP"/TransformFunctions/arm_rfft_fast_f32.c "$DSP"/TransformFunctions/arm_rfft_fast_init_f32.c "$DSP"/TransformFunctions/arm_cfft_f32.c \
        "$DSP"/TransformFunctions/arm_cfft_radix8_f32.c "$DSP"/CommonTables/arm_common_tables.c "$DSP"/CommonTables/arm_const_structs.c \
        $(ls "$D"/ui/v2/*.c | grep -vE '/(ui_v2_radio|gfx_lcd_mchf|splash|splash_assets_gen|scope_clean|overlay)\.c') \
        $(find "$D"/contest "$D"/memories "$D"/timesync "$D"/log "$D"/digimodes -name '*.c'); do echo "\"$(W "$f")\""; done
      echo "-Fe:t.exe"; } > args.rsp
    cmd //c "$(W "$ROOT/tools/hostcc.bat")" "@args.rsp" > build.log 2>&1; rc=$?
    grep -aE 'error|warning' build.log | grep -v 'arm_math.h' | sed 's|C:.*UHSDR.||' | sort | uniq | head -${LINES_MAX:-60}
    exit $rc
fi
rm -f ./*.ppm
rc=0
if [ -z "$2" ]; then      # six at the same time
    for i in 0 1 2 3 4 5; do ./t.exe "$1" $i/6 > part$i.log 2>&1 & done; wait
    cat part?.log; rm -f part?.log
else ./t.exe "$@" 2>&1; rc=$?; fi
ls ./*.ppm > /dev/null 2>&1 && ls ./*.ppm | sed 's/\.ppm$//' | xargs -P 6 -I{} python -I "$ROOT/sim/png_write.py" {}.ppm {}.png 2
rm -f ./*.ppm
exit $rc
