#!/bin/bash
# See tests/host/micname_test.c
cd "$(dirname "$0")/../.."; B=$(mktemp -d); trap 'rm -rf "$B"' EXIT; F="-w -std=gnu11 -O1 -g -fshort-wchar -fno-builtin -fno-stack-protector -fcommon -Isrc/kernel -Isrc/lib/include -I$B"
cp src/kernel/mic.c $B/mic_part.h; gcc -c $F tests/host/micname_test.c -o $B/t.o || exit 1
nm -u $B/t.o | awk '{print $2}' | while read s; do case $s in atoi|calloc|free|malloc|mem*|realloc|snprintf|sprintf|str*|printf|__*) ;; *) echo "long long $s() { return 0; }";; esac; done > $B/rest.c
gcc -c -w -fno-builtin $B/rest.c -o $B/rest.o && gcc $B/t.o $B/rest.o -o $B/t && timeout 20 $B/t
