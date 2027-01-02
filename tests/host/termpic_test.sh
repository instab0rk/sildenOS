#!/bin/bash
# Pictures in a terminal, without sildenOS: tests/host/termpic_test.sh [what a program wrote] [how many cells wide, 8]
cd "$(dirname "$0")/../.."; B=$(mktemp -d); trap 'rm -rf "$B"' EXIT
mkdir $B/i; cat > $B/i/kernel.h <<'X'
#pragma once
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef unsigned char u8; typedef unsigned short u16; typedef unsigned u32; typedef unsigned long long u64; typedef long long i64;
enum { C_BACK, C_NODE }; extern struct Sys { int fw, fh; } sys; u32 theme_rgb(int i); int spawn(int (*f)(void *), void *a), task_done(int i), task_join(int i); void invalidate(void), redraw(void);
X
{ echo "#pragma once"; echo "#include \"kernel.h\""; cat src/kernel/termpic.h; } > $B/i/termpic.h
python3 -I - src/kernel/term.c tests/host/termpic_test.c > $B/test.c <<'X'
import sys
t=[l for l in open(sys.argv[1],encoding='utf8') if l.startswith('void term_pic')]; assert len(t)==2; sys.stdout.write(open(sys.argv[2],encoding='utf8').read().replace('@TERM@',''.join(t)).replace('../../src/kernel/vt','vt'))
X
cat > $B/rest.c <<'X'
#include "kernel.h"
struct Sys sys = { 10, 20 }; static int r; u32 theme_rgb(int i) { return 0x101010; } int spawn(int (*f)(void *), void *a) { r = f(a); return 1; } int task_done(int i) { return 1; } int task_join(int i) { return r; } void invalidate(void) {} void redraw(void) {}
int image_fit(const u8 *d, int n, int w, int h, u32 back, u32 *o, int *iw, int *ih) { int i; for (i = 0; i < w * h; i++) o[i] = 0x123456; return d[0] == 0x89; }
X
sed -n 1,999p src/kernel/vt.h > $B/vt.h; cp src/kernel/vtseq.h $B/; cp src/kernel/termpic.c $B/tp.c
gcc -std=gnu11 -O1 -g -w -fsanitize=address,undefined -I$B/i -I$B $B/test.c $B/tp.c $B/rest.c -o $B/t 2>$B/e || gcc -std=gnu11 -O1 -g -w -I$B/i -I$B $B/test.c $B/tp.c $B/rest.c -o $B/t || exit 1
ASAN_OPTIONS=detect_leaks=0 timeout 40 $B/t ${1:+"$1"} ${2:+"$2"}
