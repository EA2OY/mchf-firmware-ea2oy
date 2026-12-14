#!/bin/sh
# EA2OY P3 host unit tests & simulator PNG renders (MSVC via tools/hostcc.bat).
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(cd "$HERE/../.." && pwd)"
V2="$ROOT/mchf-eclipse/drivers/ui/v2"
SIM="$ROOT/sim"
OUT="$HERE/out"
OBJ="$HERE/obj"
mkdir -p "$OUT" "$OBJ"
cd "$OBJ"
cmd //c "$(cygpath -w "$ROOT/tools/hostcc.bat")" -nologo -std:c11 -W3 -WX -DGFX_SIM -D_CRT_SECURE_NO_WARNINGS \
  -I"$(cygpath -w "$V2")" -I"$(cygpath -w "$SIM")" \
  "$(cygpath -w "$HERE/test_p3.c")" \
  "$(cygpath -w "$SIM/lcd_sim.c")" \
  "$(cygpath -w "$V2/gfx.c")" \
  "$(cygpath -w "$V2/gfx_theme.c")" \
  "$(cygpath -w "$V2/widgets.c")" \
  "$(cygpath -w "$V2/gfx_fonts_gen.c")" \
  "$(cygpath -w "$V2/menu_v2.c")" \
  "$(cygpath -w "$V2/quick_menu.c")" \
  -Fe:test_p3.exe
./test_p3.exe "$(cygpath -w "$OUT")"
for f in "$OUT"/*.ppm; do
  python -I "$SIM/png_write.py" "$f" "${f%.ppm}.png" 2
  rm -f "$f"
done
ls -la "$OUT"
