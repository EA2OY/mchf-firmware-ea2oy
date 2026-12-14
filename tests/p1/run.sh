#!/bin/sh
# EA2OY fork: build and run the P1 PC tests (MSVC via tools/hostcc.bat).
set -e
HERE="$(cd "$(dirname "$0")/../.." && pwd)"
V2=mchf-eclipse/drivers/ui/v2
mkdir -p "$HERE/tests/p1/obj" && cd "$HERE/tests/p1/obj"
cmd //c "$(cygpath -w "$HERE/tools/hostcc.bat")" -nologo -std:c11 -W3 -DGFX_SIM -D_CRT_SECURE_NO_WARNINGS \
  -I"$HERE/$V2" -I"$HERE/sim" "$HERE/tests/p1/test_gfx.c" "$HERE/sim/lcd_sim.c" "$HERE/$V2/gfx.c" \
  "$HERE/$V2/gfx_theme.c" "$HERE/$V2/widgets.c" "$HERE/$V2/gfx_fonts_gen.c" -Fe:test_gfx.exe >/dev/null
./test_gfx.exe
