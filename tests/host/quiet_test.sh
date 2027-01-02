#!/usr/bin/env bash
# See tests/host/quiet_test.c
set -euo pipefail
cd "$(dirname "$0")/../.."; T=$(mktemp -d); trap 'rm -rf "$T"' EXIT; L=src/kernel/lx.c
grep '^void sk_places(' src/kernel/lxsock.c > "$T/sock.h"; grep -o 'u32 sk_at(File \*f).*' src/kernel/lxsock.c >> "$T/sock.h"
sed -n '/^static struct Quiet/,/^static u64 who_/p' $L > "$T/bits.h"; sed -n '/^static int moved_(/,/^static int job_threads/p' $L | sed '$d' > "$T/look.h"; sed -n '/^static int places(/,/^\/\* what has to be looked at now and then/p' $L >> "$T/look.h"
for f in sock bits look; do [ -s "$T/$f.h" ]; done; gcc -std=gnu11 -O1 -g -w -I"$T" -o "$T/t" tests/host/quiet_test.c; timeout 60 "$T/t" ${1:-40}
