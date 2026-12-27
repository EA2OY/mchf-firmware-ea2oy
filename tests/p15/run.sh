#!/bin/sh
# EA2OY P15 host tests: fixes and additions of 2.9. The parts run at the same time. sh tests/p15/run.sh [only the parts that begin with this]
ONLY="$1"
HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(cd "$HERE/../.." && pwd)"
M="$ROOT/mchf-eclipse/drivers"
D="$M/digimodes"
W() { cygpath -w "$1"; }
t() { # name, sources... (options before them)
    n=$1; shift
    case "$n" in "$ONLY"*) ;; *) return ;; esac
    mkdir -p "$HERE/out/$n"
    ( cd "$HERE/out/$n" || exit 1
      cmd //c "$(W "$ROOT/tools/hostcc.bat")" -nologo -std:c11 -W3 -O2 -D_CRT_SECURE_NO_WARNINGS -DGFX_SIM "$@" -Fe:t.exe > build.log 2>&1 \
        && ./t.exe > run.log 2>&1; echo $? > rc ) &
    ALL="$ALL $n"
}
t qso -I"$(W "$D/ftx")" -I"$(W "$M/log")" -I"$(W "$M/timesync")" "$(W "$HERE/test_qso_limits.c")" "$(W "$D/ftx/ftx_qso.c")" "$(W "$M/log/log_util.c")"
t ops -I"$(W "$D/ftx")" -I"$(W "$M/log")" -I"$(W "$M/timesync")" "$(W "$HERE/test_ftx_ops.c")" "$(W "$D/ftx/ftx_qso.c")" "$(W "$D/ftx/ftx_ops.c")" "$(W "$D/ftx/ftx_cty.c")" "$(W "$M/log/log_util.c")"
t fax -I"$(W "$D/wefax")" "$(W "$HERE/test_fax_pulse.c")" "$(W "$D/wefax/wefax.c")" "$(W "$D/sstv/fm_demod.c")"
t nvmsg -I"$(W "$D/navtex")" "$(W "$HERE/test_navtex_msg.c")" "$(W "$D/navtex/navtex_msg.c")"
t navtex -I"$(W "$ROOT/tests/p9")" -I"$(W "$D/navtex")" -I"$(W "$D/common")" "$(W "$HERE/test_navtex_mid.c")" "$(W "$D/navtex/navtex.c")" "$(W "$D/common/digitext.c")"
CM="$ROOT/mchf-eclipse/basesw/mcHF/Drivers/CMSIS"; DSP="$CM/DSP_Lib/Source"; F="$D/ftx"
CMSIS="-D__CSMC__ -DARM_MATH_CM4 -D__CORE_CM4_H_GENERIC -D__CORE_CM4_H_DEPENDANT -wd4267 -wd4244 -wd4305 -wd4090"
FTX=""
for x in "$F"/ftx.c "$F"/ftx_tx.c "$F"/ftx_msg.c "$F"/ftx_sin.c "$F"/ft8lib/monitor.c "$F"/ft8lib/decode.c "$F"/ft8lib/ldpc.c "$F"/ft8lib/constants.c \
         "$F"/ft8lib/crc.c "$F"/ft8lib/encode.c "$F"/ft8lib/message.c "$F"/ft8lib/text.c "$DSP"/TransformFunctions/arm_rfft_fast_f32.c \
         "$DSP"/TransformFunctions/arm_rfft_fast_init_f32.c "$DSP"/TransformFunctions/arm_cfft_f32.c "$DSP"/TransformFunctions/arm_cfft_radix8_f32.c \
         "$DSP"/CommonTables/arm_common_tables.c "$ROOT"/tests/p5/host_cmsis_shim.c; do FTX="$FTX $(W "$x")"; done
t answer $CMSIS -FI"$(W "$ROOT/tests/p5/shim/host_cm_prelude.h")" -I"$(W "$CM/Include")" -I"$(W "$F")" -I"$(W "$F/ft8lib")" "$(W "$HERE/test_ftx_answer.c")" $FTX
SS="$D/sstv"
t fskid -I"$(W "$SS")" "$(W "$HERE/test_fskid.c")" "$(W "$SS/sstv.c")" "$(W "$SS/sstv_modes.c")" "$(W "$SS/sstv_tx.c")" "$(W "$SS/fm_demod.c")" "$(W "$SS/fskid.c")"
t dsc -I"$(W "$D/dsc")" "$(W "$HERE/test_dsc.c")" "$(W "$D/dsc/dsc.c")" "$(W "$D/dsc/dsc_text.c")"
t ibp -I"$(W "$D/wspr")" "$(W "$HERE/test_ibp.c")" "$(W "$D/wspr/ibp.c")"
for part in 1 2 3; do t wspr$part -DPART=$part $CMSIS -FI"$(W "$ROOT/tests/p5/shim/host_cm_prelude.h")" -I"$(W "$CM/Include")" -I"$(W "$D/wspr")" "$(W "$HERE/test_wspr_rx.c")" "$(W "$D/wspr/wspr_rx.c")" \
  "$(W "$D/wspr/wspr.c")" "$(W "$DSP/TransformFunctions/arm_cfft_f32.c")" "$(W "$DSP/TransformFunctions/arm_cfft_radix8_f32.c")" \
  "$(W "$DSP/CommonTables/arm_common_tables.c")" "$(W "$DSP/CommonTables/arm_const_structs.c")" "$(W "$ROOT/tests/p5/host_cmsis_shim.c")"; done
U="$M/ui/v2"
for part in 1 2 3; do t listen$part -DPART=$part $CMSIS -FI"$(W "$ROOT/tests/p5/shim/host_cm_prelude.h")" -I"$(W "$ROOT/tests/p13/stub")" -I"$(W "$CM/Include")" -I"$(W "$U")" -I"$(W "$D/wspr")" \
  -I"$(W "$D/dsc")" -I"$(W "$D/ftx")" -I"$(W "$D/common")" -I"$(W "$D/cw2")" -I"$(W "$D/navtex")" -I"$(W "$M/timesync")" -I"$(W "$ROOT/sim")" -I"$(W "$ROOT/mchf-eclipse/hardware")" -I"$(W "$M/usb/host/fenix")" \
  "$(W "$HERE/test_listen.c")" "$(W "$U/listen_apps.c")" "$(W "$ROOT/sim/lcd_sim.c")" "$(W "$U/gfx.c")" "$(W "$U/gfx_theme.c")" "$(W "$U/widgets.c")" "$(W "$U/gfx_fonts_gen.c")" "$(W "$U/screen.c")" \
  "$(W "$D/dsc/dsc.c")" "$(W "$D/dsc/dsc_text.c")" "$(W "$D/wspr/ibp.c")" "$(W "$D/wspr/wspr_rx.c")" "$(W "$D/wspr/wspr.c")" "$(W "$D/ftx/ftx_geo.c")" "$(W "$D/common/digitext.c")" "$(W "$D/common/digitext_view.c")" "$(W "$D/navtex/navtex_msg.c")" \
  "$(W "$DSP/TransformFunctions/arm_cfft_f32.c")" "$(W "$DSP/TransformFunctions/arm_cfft_radix8_f32.c")" \
  "$(W "$DSP/CommonTables/arm_common_tables.c")" "$(W "$DSP/CommonTables/arm_const_structs.c")" "$(W "$ROOT/tests/p5/host_cmsis_shim.c")"; done
wait
for f in "$HERE"/out/listen*/*.ppm; do [ -f "$f" ] && python -I "$ROOT/sim/png_write.py" "$(W "$f")" "$(W "${f%.ppm}.png")" 2 && rm -f "$f"; done
bad=0
for n in $ALL; do
    echo "== $n"; cat "$HERE/out/$n/run.log" 2>/dev/null || grep -aiE 'error|fatal' "$HERE/out/$n/build.log"
    grep -aiE 'warning C' "$HERE/out/$n/build.log" | grep -v 'arm_math.h'
    [ "$(cat "$HERE/out/$n/rc")" = 0 ] || { echo "== $n FAILED"; bad=1; }
done
exit $bad
