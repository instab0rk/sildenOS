#!/bin/bash
# The terminals' prompts, without sildenOS: tests/host/term_test.sh [another term.c]
cd "$(dirname "$0")/../.."; T=${1:-src/kernel/term.c}; B=$(mktemp -d); trap 'rm -rf "$B"' EXIT
F="-w -std=gnu11 -O1 -g -fshort-wchar -fno-builtin -fno-stack-protector -fcommon -Isrc/kernel -Isrc/lib/include"
gcc -c $F -Dprintf=t_printf "$T" -o $B/term.o && gcc -c $F tests/host/term_test.c -o $B/test.o || exit 1
# all that the test does not have does nothing; the variables are zeros
{ echo 'int brk_zero; int *nobreak = &brk_zero;'; nm -u $B/term.o | awk '{print $2}' | while read s; do
    nm $B/test.o | grep -qE " [TDBC] $s$" && continue
    case $s in nobreak|atoi|calloc|free|malloc|mem*|realloc|snprintf|sprintf|str*) ;; brk_flag|tile_back|tray_on|side_on|clip_*|cursor_shown) echo "long long $s[64];";; *) echo "long long $s() { return 0; }";; esac; done; } > $B/rest.c
gcc -c -w -std=gnu11 -fno-builtin $B/rest.c -o $B/rest.o && gcc $B/term.o $B/test.o $B/rest.o -o $B/t && timeout 20 $B/t
