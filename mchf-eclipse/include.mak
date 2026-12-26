SUBDIRS := \
. \
hardware \
hardware/board_configs \
drivers/freedv \
drivers/audio \
drivers/ui/oscillator \
drivers/ui/ \
misc/v_eprom \
drivers/ui/lcd \
drivers/ui/encoder \
drivers/audio/codec \
drivers/audio/softdds \
misc \
drivers/audio/cw \
drivers/ui/menu \
 \
drivers/cat \
drivers/audio/filters \
src \
src/bootloader \
drivers/diag \
drivers/usb/device/class/composite \
drivers/usb/device/class/AUDIO/Inc \
drivers/usb/device/class/CDC/Inc \
drivers/usb/host/class/HID/Inc \
drivers/usb/app \


# ---- EA2OY fork: new module directories (sources compiled automatically) ----
EA2OY_DIRS := \
drivers/ui/v2 \
drivers/timesync \
drivers/digimodes/common \
drivers/digimodes/ftx \
drivers/digimodes/ftx/ft8lib \
drivers/digimodes/jtty \
drivers/contest \
drivers/memories \
drivers/digimodes/sstv \
drivers/digimodes/wefax \
drivers/digimodes/navtex \
drivers/digimodes/dsc \
drivers/digimodes/cw2 \
drivers/digimodes/wspr \
drivers/log \
drivers/instr \
drivers/debug \
drivers/tools \
drivers/usb/host/fenix

SUBDIRS += $(EA2OY_DIRS)
