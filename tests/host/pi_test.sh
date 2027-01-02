#!/usr/bin/env bash
# The locks with priority inheritance out of src/kernel/lx.c, with threads that are only pretended.   tests/host/pi_test.sh      (tests/linux/pi.c is the one for a real start)
set -euo pipefail
cd "$(dirname "$0")/../.."; T=$(mktemp -d); trap 'rm -rf "$T"' EXIT; sed -n '/^enum { WAITS = /,/^static i64 futex(/p' src/kernel/lx.c | sed '$d' > "$T/pi.h"; [ -s "$T/pi.h" ]; gcc -O1 -g -w -I"$T" -o "$T/t" tests/host/pi_test.c; timeout 60 "$T/t"
