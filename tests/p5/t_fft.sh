. "$(dirname "$0")/build_common.sh"
cd "$OUT" && hc $HOSTFLAGS $CMSIS_FLAGS -I "$FT/ft8lib" "$T/test_fft.c" $LIB_SRC $CMSIS_SRC -Fo:"$(cygpath -w $OUT)\\" -Fe:test_fft.exe 2>&1 | grep -v "^[a-z_0-9]*\.c$" ; ./test_fft.exe
