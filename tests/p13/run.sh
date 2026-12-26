#!/bin/sh
# EA2OY fork: contest, voice files, memories and their screens on the PC (MSVC via tools/hostcc.bat).
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(cd "$HERE/../.." && pwd)"
D="$ROOT/mchf-eclipse/drivers"
mkdir -p "$HERE/out"
cd "$HERE/out"
w() { cygpath -w "$1"; }
cmd //c "$(w "$ROOT/tools/hostcc.bat")" -nologo -std:c11 -W3 -WX -wd4244 -wd4305 -DGFX_SIM -DQSOLOG_HOST_TEST -D_CRT_SECURE_NO_WARNINGS \
  -I"$(w "$HERE/stub")" -I"$(w "$D/usb/host/fenix")" -I"$(w "$D/digimodes/ftx")" -I"$(w "$D/digimodes/sstv")" -I"$(w "$D/digimodes/wspr")" -I"$(w "$D/contest")" -I"$(w "$D/memories")" -I"$(w "$D/log")" -I"$(w "$D/ui/v2")" -I"$(w "$D/timesync")" \
  -I"$(w "$D/digimodes/jtty")" -I"$(w "$D/digimodes/common")" -I"$(w "$ROOT/sim")" -I"$(w "$ROOT/mchf-eclipse/hardware")" \
  "$(w "$HERE/test_p13.c")" "$(w "$ROOT/sim/lcd_sim.c")" \
  "$(w "$D/ui/v2/gfx.c")" "$(w "$D/ui/v2/gfx_theme.c")" "$(w "$D/ui/v2/widgets.c")" "$(w "$D/ui/v2/gfx_fonts_gen.c")" "$(w "$D/ui/v2/screen.c")" "$(w "$D/ui/v2/text_edit.c")" \
  "$(w "$D/contest/contest.c")" "$(w "$D/contest/voice_wav.c")" "$(w "$D/contest/screen_contest.c")" \
  "$(w "$D/contest/voice_tx.c")" "$(w "$D/contest/voice_rec.c")" "$(w "$D/contest/screen_voice.c")" "$(w "$D/contest/text_tx.c")" "$(w "$D/contest/msgs.c")" "$(w "$D/contest/screen_texts.c")" \
  "$(w "$D/ui/v2/ui_v2_kbd.c")" "$(w "$D/usb/host/fenix/usb_kbd.c")" \
  "$(w "$D/memories/memories.c")" "$(w "$D/memories/screen_memories.c")" \
  "$(w "$D/digimodes/jtty/screen_jtty.c")" "$(w "$D/digimodes/jtty/jtty_codec.c")" "$(w "$D/digimodes/common/station_id.c")" "$(w "$D/timesync/timesync_util.c")" \
  "$(w "$D/log/qso_log.c")" "$(w "$D/log/log_storage.c")" "$(w "$D/log/log_util.c")" "$(w "$D/log/adif.c")" "$(w "$D/log/log_cat.c")" "$(w "$D/log/log_fs.c")" "$(w "$D/log/log_usb.c")" \
  -Fe:test_p13.exe
rc=0
./test_p13.exe . || rc=1
for f in *.ppm; do python -I "$ROOT/sim/png_write.py" "$f" "${f%.ppm}.png" 2; rm -f "$f"; done
exit $rc
