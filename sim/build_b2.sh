#!/bin/sh
# EA2OY fork: build the Beta 2 main-screen simulator (real screen_main.c). Usage: sh sim/build_b2.sh before|after
set -e
MODE="${1:-after}"
HERE="$(cd "$(dirname "$0")/.." && pwd)"
cd "$HERE"
V2=mchf-eclipse/drivers/ui/v2
mkdir -p sim/out sim/obj
cd sim/obj
DEFS=""
EXTRA=""
if [ "$MODE" = "after" ]; then
  DEFS="-DB2_AFTER"
  EXTRA="$HERE/$V2/osd.c $HERE/$V2/band_sel.c"
fi
cmd //c "$(cygpath -w "$HERE/tools/hostcc.bat")" -nologo -std:c11 -W3 -DGFX_SIM $DEFS -D_CRT_SECURE_NO_WARNINGS \
  -I"$HERE/$V2" -I"$HERE/sim" \
  "$HERE/sim/b2_main_demo.c" "$HERE/sim/lcd_sim.c" "$HERE/$V2/gfx.c" "$HERE/$V2/gfx_theme.c" \
  "$HERE/$V2/widgets.c" "$HERE/$V2/gfx_fonts_gen.c" "$HERE/$V2/screen.c" "$HERE/$V2/screen_main.c" \
  "$HERE/$V2/bandplan_iaru_r1.c" $EXTRA -Fe:b2_$MODE.exe
./b2_$MODE.exe "$HERE/sim/out"
for f in "$HERE"/sim/out/b2_*.ppm; do
  python -I "$HERE/sim/png_write.py" "$f" "${f%.ppm}.png" 2
  rm -f "$f"
done
ls "$HERE"/sim/out | grep b2_
