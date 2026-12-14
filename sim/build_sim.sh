#!/bin/sh
# EA2OY fork: build the UI v2 PC simulator (MSVC via tools/hostcc.bat) and write sim/out/*.png
set -e
HERE="$(cd "$(dirname "$0")/.." && pwd)"
cd "$HERE"
V2=mchf-eclipse/drivers/ui/v2
mkdir -p sim/out sim/obj
cd sim/obj
cmd //c "$(cygpath -w "$HERE/tools/hostcc.bat")" -nologo -std:c11 -W3 -DGFX_SIM -D_CRT_SECURE_NO_WARNINGS \
  -I"$HERE/$V2" -I"$HERE/sim" \
  "$HERE/sim/demo_main.c" "$HERE/sim/lcd_sim.c" "$HERE/$V2/gfx.c" "$HERE/$V2/gfx_theme.c" \
  "$HERE/$V2/widgets.c" "$HERE/$V2/gfx_fonts_gen.c" -Fe:demo.exe
./demo.exe "$HERE/sim/out"
for f in "$HERE"/sim/out/*.ppm; do
  python -I "$HERE/sim/png_write.py" "$f" "${f%.ppm}.png" 2
  rm -f "$f"
done
ls -la "$HERE/sim/out"
