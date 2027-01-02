#!/usr/bin/env bash
# See tests/host/float_test.c
set -euo pipefail
O=$(mktemp -d); trap 'rm -rf "$O"' EXIT; cd "$(dirname "$0")/../.."
sed -n '/^enum { SHX = /,/^#endif/p' src/kernel/screen.c | sed '$d' > "$O/float.h"; gcc -std=gnu11 -O1 -g -w -I"$O" -o "$O/t" tests/host/float_test.c; "$O/t" ${1:+"$1"}
