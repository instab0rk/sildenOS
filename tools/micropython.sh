#!/usr/bin/env bash
# Makes src/vendor/micropython/genhdr again, after a change in its mpconfigport.h. Needs gcc, make, python3 and the sources of MicroPython 1.26.1:
#   tools/micropython.sh <folder of the unpacked micropython-1.26.1>
set -euo pipefail
cd "$(dirname "$0")/.."; TOP=$(realpath "${1:?the folder with the sources of MicroPython 1.26.1}"); V=$PWD/src/vendor/micropython; W=$(mktemp -d); trap 'rm -rf "$W"' EXIT
cp "$V/mpconfigport.h" "$V/mphalport.h" "$W/"; printf 'Q(%s)\n' write read readline readlines flush close TextIOWrapper > "$W/qstrdefsport.h"
cat > "$W/Makefile" <<M
MICROPYTHON_TOP = $TOP
QSTR_DEFS = qstrdefsport.h
SRC_QSTR += \$(addprefix extmod/,modjson.c modre.c modrandom.c modheapq.c modbinascii.c modhashlib.c)
include \$(MICROPYTHON_TOP)/ports/embed/embed.mk
M
make -C "$W" > "$W/log" 2>&1 || { tail -20 "$W/log"; exit 1; }
cp "$W"/build-embed/genhdr/{moduledefs.h,mpversion.h,qstrdefs.generated.h,root_pointers.h} "$V/genhdr/"; echo "done: $V/genhdr"
