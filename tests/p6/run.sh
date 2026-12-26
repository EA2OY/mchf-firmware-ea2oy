#!/bin/sh
# EA2OY fork: build and run P6 PC tests + simulator PNG renders (MSVC via tools/hostcc.bat).
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(cd "$HERE/../.." && pwd)"
V2="$ROOT/mchf-eclipse/drivers/ui/v2"
FTX="$ROOT/mchf-eclipse/drivers/digimodes/ftx"
COMMON="$ROOT/mchf-eclipse/drivers/digimodes/common"
LOG="$ROOT/mchf-eclipse/drivers/log"
TS="$ROOT/mchf-eclipse/drivers/timesync"
mkdir -p "$HERE/obj" "$HERE/out"
cd "$HERE/obj"
cmd //c "$(cygpath -w "$ROOT/tools/hostcc.bat")" -nologo -std:c11 -W3 -WX -DGFX_SIM -D_CRT_SECURE_NO_WARNINGS \
  -I"$(cygpath -w "$V2")" -I"$(cygpath -w "$FTX")" -I"$(cygpath -w "$COMMON")" -I"$(cygpath -w "$LOG")" -I"$(cygpath -w "$TS")" -I"$(cygpath -w "$ROOT/sim")" \
  "$(cygpath -w "$HERE/test_p6.c")" \
  "$(cygpath -w "$ROOT/sim/lcd_sim.c")" \
  "$(cygpath -w "$V2/gfx.c")" \
  "$(cygpath -w "$V2/gfx_theme.c")" \
  "$(cygpath -w "$V2/widgets.c")" \
  "$(cygpath -w "$V2/gfx_fonts_gen.c")" \
  "$(cygpath -w "$V2/screen.c")" \
  "$(cygpath -w "$LOG/log_util.c")" \
  "$(cygpath -w "$FTX/ftx_cty.c")" \
  "$(cygpath -w "$FTX/ftx_geo.c")" \
  "$(cygpath -w "$FTX/ftx_ops.c")" \
  "$(cygpath -w "$FTX/ftx_qso.c")" \
  "$(cygpath -w "$FTX/screen_ftx.c")" \
  "$(cygpath -w "$COMMON/station_id.c")" \
  -Fe:test_p6.exe
./test_p6.exe "$(cygpath -w "$HERE/out")"
for f in "$HERE"/out/*.ppm; do
  python -I "$ROOT/sim/png_write.py" "$f" "${f%.ppm}.png" 2
  rm -f "$f"
done
ls -la "$HERE/out"
