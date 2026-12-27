#!/bin/sh
# EA2OY fork: build and run the P10 PC tests + simulator PNG renders (MSVC via tools/hostcc.bat).
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(cd "$HERE/../.." && pwd)"
V2="$ROOT/mchf-eclipse/drivers/ui/v2"
TS="$ROOT/mchf-eclipse/drivers/timesync"
WSPR="$ROOT/mchf-eclipse/drivers/digimodes/wspr"

mkdir -p "$HERE/obj" "$HERE/out"
cd "$HERE/obj"
cmd //c "$(cygpath -w "$ROOT/tools/hostcc.bat")" -nologo -std:c11 -W3 -WX -O2 -DGFX_SIM -D_CRT_SECURE_NO_WARNINGS \
  -I"$(cygpath -w "$WSPR")" -I"$(cygpath -w "$V2")" -I"$(cygpath -w "$V2/..")" -I"$(cygpath -w "$TS")" -I"$(cygpath -w "$ROOT/sim")" \
  "$(cygpath -w "$HERE/test_p10.c")" \
  "$(cygpath -w "$WSPR/wspr.c")" \
  "$(cygpath -w "$WSPR/beacon.c")" \
  "$(cygpath -w "$WSPR/elecraft_t1.c")" \
  "$(cygpath -w "$WSPR/tools_screens.c")" \
  "$(cygpath -w "$TS/timesync_util.c")" \
  "$(cygpath -w "$ROOT/sim/lcd_sim.c")" \
  "$(cygpath -w "$V2/gfx.c")" \
  "$(cygpath -w "$V2/gfx_theme.c")" \
  "$(cygpath -w "$V2/widgets.c")" \
  "$(cygpath -w "$V2/gfx_fonts_gen.c")" \
  "$(cygpath -w "$V2/screen.c")" \
  -Fe:test_p10.exe

./test_p10.exe "$(cygpath -w "$HERE/out")"
for f in "$HERE"/out/*.ppm; do
  python -I "$ROOT/sim/png_write.py" "$f" "${f%.ppm}.png" 2
  rm -f "$f"
done
ls -la "$HERE/out"
