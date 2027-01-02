#!/usr/bin/env bash
# Builds and runs tests/host/apart_test.c with the layer's real source (see lx_host.sh, which makes the other parts).
set -euo pipefail
O=$(mktemp -d); trap 'rm -rf "$O"' EXIT; cd "$(dirname "$0")/../.."; tests/host/lx_host.sh "$O" >/dev/null 2>&1; I=$(gcc -print-file-name=include)
F=(-std=gnu11 -g -O1 -w -fno-strict-aliasing -fno-builtin -Isrc/kernel -Isrc/lib/include -Itests/host -I"$O" -nostdinc -isystem "$I" '-Dasm(...)=')
gcc "${F[@]}" -c tests/host/apart_test.c -o "$O/a.o"; objcopy --redefine-sym main=lx_host_main --globalize-symbol=per_ms "$O/host.o"
gcc -o "$O/a" "$O"/{a,lxfs,gamelib,lxsock,lxwatch,lxipc,lxnv,wl,keymap,sqfs,zstd,host,os}.o -lpthread -lrt 2>/dev/null; "$O/a"
