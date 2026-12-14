#!/bin/sh
cd "$(dirname "$0")/out" || exit 1
D=../../../mchf-eclipse/drivers/digimodes
cmd //c "$(cygpath -w ../../../tools/hostcc.bat)" -nologo -std:c11 -W3 -O2 -DCW2_TEST_HOOKS ../test_cw.c $D/common/digitext.c $D/cw2/cw2.c -Fe:test_cw.exe -Fo:./ 2>&1 | grep -i -E "warning|error"
