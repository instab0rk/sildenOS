#!/usr/bin/env bash
# See tests/host/names_test.c. OLD=<another lxfs.c>: the answers of both are compared.    tests/host/names_test.sh [first seed] [how many]
set -euo pipefail
cd "$(dirname "$0")/../.."; A=${1:-1} N=${2:-6}; O=$(mktemp -d); trap 'rm -rf "$O"' EXIT; bash tests/host/lx_host.sh "$O" > /dev/null
I=$(gcc -print-file-name=include); F=(-std=gnu11 -g -O1 -w -fno-strict-aliasing -fno-builtin -Isrc/kernel -Isrc/lib/include -Itests/host -I"$O" -nostdinc -isystem "$I")
gcc "${F[@]}" -Dmain=host_main -DNAMES_TEST -c tests/host/lx_host.c -o "$O/host.o"
one() { gcc "${F[@]}" '-Dasm(...)=' -c tests/host/names_test.c -o "$O/$1.o" "${@:2}"; gcc -o "$O/$1" "$O/$1.o" "$O"/{lx,gamelib,lxsock,lxwatch,lxipc,lxnv,wl,keymap,sqfs,zstd,host,os}.o -lpthread -lrt; }
one new; [ -z "${OLD:-}" ] || one old -DOLD_CODE "-DLXFS=\"$(realpath "$OLD")\""
run() { mkdir -p "$O/r_$1_$2/home/.games"; "$O/$1" "$O/r_$1_$2" "$2" > "$O/$1_$2" 2> "$O/$1_$2.log" || { tail -12 "$O/$1_$2"; echo "FAILED: seed $2"; return 1; }; }
for ((s = A; s < A + N; s++)); do run new $s || exit 1; if [ -n "${OLD:-}" ]; then run old $s || exit 1; cmp "$O/new_$s" "$O/old_$s" || { diff "$O/new_$s" "$O/old_$s" | head; echo "FAILED: seed $s: other answers"; exit 1; }; diff -r "$O/r_new_$s" "$O/r_old_$s" || { echo "FAILED: seed $s: other files"; exit 1; }; fi; done; echo "  ok   seeds $A to $((A + N - 1)), 4000 steps each"
mkdir -p "$O/big/home/.games"; "$O/new" "$O/big" 5 big 2> "$O/big.log" | tail -2; [ "${PIPESTATUS[0]}" = 0 ] || { tail -5 "$O/big.log"; exit 1; }
for x in new ${OLD:+old}; do mkdir -p "$O/fast_$x/home/.games"; echo "  $x: $("$O/$x" "$O/fast_$x" 1 fast | tail -1)"; done
