#!/bin/sh
# usage: hc.sh <cl args...>  (runs MSVC via tools/hostcc.bat; use dash options)
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
cmd //c "$(cygpath -w "$ROOT/tools/hostcc.bat")" "$@"
