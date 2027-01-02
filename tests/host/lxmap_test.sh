#!/usr/bin/env bash
# See tests/host/lxmap_test.c
set -euo pipefail
O=$(mktemp -d); trap 'rm -rf "$O"' EXIT; cd "$(dirname "$0")/../.."
sed -n '/^\/\* ---- pages\. /,/^\/\* ---- the lock ---- \*\//p' src/kernel/box.c > "$O/box_mem.c"
gcc -std=gnu11 -g -O1 -w -fno-strict-aliasing -fno-builtin -Isrc/kernel -Isrc/lib/include -I"$O" '-Dasm(...)=' -o "$O/t" tests/host/lxmap_test.c; "$O/t"
