#!/usr/bin/env bash
# Builds tests/host/lx_host.c (see there) into the given folder.
set -euo pipefail
O=${1:?where to}; mkdir -p "$O"; O=$(cd "$O" && pwd); cd "$(dirname "$0")/../.."; I=$(gcc -print-file-name=include); F=(-std=gnu11 -g -O2 -w -fno-strict-aliasing -fno-builtin -Isrc/kernel -Isrc/lib/include -Itests/host -I"$O" -nostdinc -isystem "$I")
sed -n '/^\/\* ---- pages\. /,/^\/\* ---- the lock ---- \*\//p' src/kernel/box.c | sed 's/for (i = 0; i < 512; i++) \*(u64 \*)(a + i \* 4096) = free_/for (i = 512; i--; ) *(u64 *)(a + i * 4096) = free_/' > "$O/box_mem.c"      # pages in rising order: fewer pieces for this Linux to keep in mind
for f in lx lxfs gamelib lxsock lxwatch lxipc lxnv wl keymap sqfs zstd; do gcc "${F[@]}" '-Dasm(...)=' -c src/kernel/$f.c -o "$O/$f.o" & done; gcc "${F[@]}" -c tests/host/lx_host.c -o "$O/host.o" & gcc -g -O2 -w -c tests/host/lx_host_os.c -o "$O/os.o" & wait
gcc -o "$O/lx_host" "$O"/{lx,lxfs,gamelib,lxsock,lxwatch,lxipc,lxnv,wl,keymap,sqfs,zstd,host,os}.o -lpthread -lrt; echo "$O/lx_host"
