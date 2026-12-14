#!/bin/sh
# EA2OY fork: build the FENIX splash simulator demo (MSVC via tools/hostcc.bat) and write sim/out/splash_*.png
# (1x, *_2x review upscales, and a contact sheet of the animation frames).
set -e
HERE="$(cd "$(dirname "$0")/.." && pwd)"
cd "$HERE"
V2=mchf-eclipse/drivers/ui/v2
mkdir -p sim/out sim/obj
rm -f sim/out/splash_*.png sim/out/splash_*.ppm
cd sim/obj
cmd //c "$(cygpath -w "$HERE/tools/hostcc.bat")" -nologo -std:c11 -W3 -DGFX_SIM -D_CRT_SECURE_NO_WARNINGS \
  -I"$HERE/$V2" -I"$HERE/sim" \
  "$HERE/sim/splash_demo.c" "$HERE/sim/lcd_sim.c" "$HERE/$V2/gfx.c" "$HERE/$V2/gfx_theme.c" \
  "$HERE/$V2/gfx_fonts_gen.c" "$HERE/$V2/splash.c" "$HERE/$V2/splash_assets_gen.c" -Fe:splash.exe
./splash.exe "$HERE/sim/out"
python -I "$HERE/sim/splash_png.py" "$HERE/sim/out"
ls "$HERE"/sim/out | grep splash_
