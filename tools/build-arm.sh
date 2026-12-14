#!/bin/sh
# EA2OY fork: build the mcHF firmware (F4) for the repo/worktree this script lives in.
# Usage: sh tools/build-arm.sh [-j N] [clean]
# Prints section sizes and the warning count (baseline: 0).
set -u
HERE="$(cd "$(dirname "$0")/.." && pwd)"
TOOLS="/c/Users/Jesus/Documents/mchf-firmware-ea2oy/tools"
export OPT_GCC_ARM="C:/Users/Jesus/Documents/mchf-firmware-ea2oy/tools/gcc-arm-8-2019-q3"
export PATH="$TOOLS/xpack-windows-build-tools-4.4.1-3/bin:$PATH"
# Short TEMP/TMP prevents GCC 8.3.1 lto-wrapper from exceeding Windows' 32 KB CreateProcess limit
mkdir -p /c/t
export TEMP="C:/t"
export TMP="C:/t"
B="$HERE/mchf-eclipse/build-f4"
mkdir -p "$B" && cd "$B" || exit 1
if [ "${1:-}" = "clean" ]; then make -f ../Makefile ROOTLOC=.. clean >/dev/null 2>&1; shift; fi
make -f ../Makefile ROOTLOC=.. -j12 fw-mchf.bin > build.log 2>&1
rc=$?
echo "BUILD_EXIT=$rc"
echo "WARNINGS=$(grep -c 'warning:' build.log)"
grep -E 'error|warning:' build.log | head -40
"$TOOLS/gcc-arm-8-2019-q3/bin/arm-none-eabi-size" -A fw-mchf.elf 2>/dev/null | grep -E '^\.(text|data|bss|ccm) '
exit $rc
