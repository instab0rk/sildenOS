#!/bin/bash
# See tests/host/lan_test.c
cd "$(dirname "$0")/../.."; B=$(mktemp -d); trap 'rm -rf "$B"' EXIT; F="-std=gnu11 -O1 -g -w -fno-builtin -Isrc/lib/include -Isrc/kernel"
gcc $F -c tests/host/lan_test.c -o $B/t.o && gcc $F -c src/kernel/firewall.c -o $B/f.o || exit 1; nm -u $B/f.o $B/t.o | awk 'NF==2{print $2}' | sort -u | while read s; do nm $B/t.o $B/f.o | grep -qE " [TDBC] $s$" && continue; printf 'int main(void){extern int %s();return !%s;}' $s $s | gcc -w -x c - -o $B/x 2>/dev/null || echo "long long $s() { return 0; }"; done > $B/r.c
gcc -w -fno-builtin -c $B/r.c -o $B/r.o && gcc $B/t.o $B/f.o $B/r.o -o $B/t && { timeout 40 $B/t && timeout 40 $B/t start; } | grep -aE "^  (ok|FAIL)|right$"; exit ${PIPESTATUS[0]}
