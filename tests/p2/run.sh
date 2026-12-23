#!/bin/sh
# EA2OY fork: build and run the P2 PC tests + simulator PNG renders (MSVC via tools/hostcc.bat).
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(cd "$HERE/../.." && pwd)"
V2="$ROOT/mchf-eclipse/drivers/ui/v2"
mkdir -p "$HERE/obj" "$HERE/out"
cd "$HERE/obj"
cmd //c "$(cygpath -w "$ROOT/tools/hostcc.bat")" -nologo -std:c11 -W3 -WX -DGFX_SIM -D_CRT_SECURE_NO_WARNINGS \
  -I"$(cygpath -w "$V2")" -I"$(cygpath -w "$ROOT/sim")" \
  "$(cygpath -w "$HERE/test_p2.c")" \
  "$(cygpath -w "$ROOT/sim/lcd_sim.c")" \
  "$(cygpath -w "$V2/gfx.c")" \
  "$(cygpath -w "$V2/gfx_theme.c")" \
  "$(cygpath -w "$V2/widgets.c")" \
  "$(cygpath -w "$V2/gfx_fonts_gen.c")" \
  "$(cygpath -w "$V2/screen.c")" \
  "$(cygpath -w "$V2/bandplan_iaru_r1.c")" \
  "$(cygpath -w "$V2/cb_band.c")" "$(cygpath -w "$V2/osd.c")" "$(cygpath -w "$V2/band_sel.c")" \
  "$(cygpath -w "$V2/screen_main.c")" \
  -Fe:test_p2.exe
./test_p2.exe "$(cygpath -w "$HERE/out")"
for f in "$HERE"/out/*.ppm; do
  python -I "$ROOT/sim/png_write.py" "$f" "${f%.ppm}.png" 2
  rm -f "$f"
done
ls -la "$HERE/out"
