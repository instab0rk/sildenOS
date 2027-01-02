#!/usr/bin/env bash
# See tests/host/home_test.c
set -euo pipefail
O=$(mktemp -d); trap 'rm -rf "$O"' EXIT; cd "$(dirname "$0")/../.."; I=$(gcc -print-file-name=include); F=(-std=gnu11 -g -O1 -w -fno-strict-aliasing -fno-builtin -Isrc/kernel -Isrc/lib/include -nostdinc -isystem "$I")
for f in fs stdfs snap snapmeta; do gcc "${F[@]}" -c src/kernel/$f.c -o "$O/$f.o" & done; gcc "${F[@]}" -c tests/host/home_test.c -o "$O/t.o"; wait; gcc -no-pie -o "$O/t" "$O"/*.o; timeout 100 "$O/t"
