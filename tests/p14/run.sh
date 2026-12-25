#!/bin/sh
# EA2OY fork: USB host (ST library, memory stick, hub and keyboard drivers) against a simulated bus, on the PC.
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(cd "$HERE/../.." && pwd)"
L="$ROOT/mchf-eclipse/basesw/mcHF/Middlewares/ST/STM32_USB_Host_Library"
D="$ROOT/mchf-eclipse/drivers/usb/host/fenix"
mkdir -p "$HERE/out"
cd "$HERE/out"
w() { cygpath -w "$1"; }
cmd //c "$(w "$ROOT/tools/hostcc.bat")" -nologo -std:c11 -W3 -wd4244 -wd4267 -wd4146 -D_CRT_SECURE_NO_WARNINGS \
  -I"$(w "$HERE/stub")" -I"$(w "$L/Core/Inc")" -I"$(w "$L/Class/MSC/Inc")" -I"$(w "$D")" \
  "$(w "$HERE/test_p14.c")" "$(w "$D/usb_hub.c")" "$(w "$D/usb_kbd.c")" \
  "$(w "$L/Core/Src/usbh_core.c")" "$(w "$L/Core/Src/usbh_ctlreq.c")" "$(w "$L/Core/Src/usbh_ioreq.c")" "$(w "$L/Core/Src/usbh_pipes.c")" \
  "$(w "$L/Class/MSC/Src/usbh_msc.c")" "$(w "$L/Class/MSC/Src/usbh_msc_bot.c")" "$(w "$L/Class/MSC/Src/usbh_msc_scsi.c")" \
  -Fe:test_p14.exe
./test_p14.exe
