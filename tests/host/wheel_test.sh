#!/bin/bash
# What a program in a terminal gets of the mouse wheel (lx_wheel and vt_mode in src/kernel/lx.c), without sildenOS: tests/host/wheel_test.sh
cd "$(dirname "$0")/../.."; B=$(mktemp -d); trap 'rm -rf "$B"' EXIT
{ cat <<'C'
#include <stdio.h>
#include <string.h>
typedef unsigned char u8; typedef unsigned u32;
#define NJOB 8
#define IN 64
static struct { u8 in[IN]; u32 iw, ir; } job[NJOB]; static struct { int on, appk, paste, mouse, sgr; } ui[NJOB]; static int uj, woke, bad, total;
#define T0 (job[uj])
static void lx_wake(void) { woke++; }
C
grep -h '^static void typed(const char' src/kernel/lx.c; grep -h '^static void vt_mode(' src/kernel/lx.c; grep -h '^int lx_wheel(' src/kernel/lx.c
cat <<'C'
static void is(const char *what, int ok) { total++; if (!ok) bad++; printf("  %s  %s\n", ok ? "ok  " : "FAIL", what); }
static int got(int j, const char *s) { int n = job[j].iw - job[j].ir, r = n == (int)strlen(s) && !memcmp(job[j].in, s, n); job[j].iw = job[j].ir = 0; return r; }
int main(void) {
    ui[3].on = ui[4].on = 1; uj = 3;
    is("a program that did not ask gets nothing", !lx_wheel(3, 1, 1, 5, 6) && got(3, ""));
    vt_mode(1000, 1); is("without 1006 neither", !lx_wheel(3, 1, 1, 5, 6)); vt_mode(1006, 1);
    is("up", lx_wheel(3, 1, 1, 5, 6) && got(3, "\033[<64;5;6M")); is("down, two notches", lx_wheel(3, 0, 2, 5, 6) && got(3, "\033[<65;5;6M\033[<65;5;6M"));
    is("outside of the window: its edge", lx_wheel(3, 1, 1, -4, 0) && got(3, "\033[<64;1;1M"));
    uj = 4; is("another terminal's turn: it goes to the right one", lx_wheel(3, 1, 1, 2, 2) && uj == 4 && got(4, "") && got(3, "\033[<64;2;2M"));
    lx_wheel(3, 1, 50, 100, 100); is("a full line of input: only whole ones", (job[3].iw - job[3].ir) % 14 == 0 && job[3].iw - job[3].ir < IN); job[3].iw = job[3].ir = 0;
    uj = 3; vt_mode(1003, 1); vt_mode(1000, 0); is("1000 off while 1003 is on: still", lx_wheel(3, 1, 1, 1, 1)); vt_mode(1003, 0); is("both off: no more", !lx_wheel(3, 1, 1, 1, 1));
    is("no such program", !lx_wheel(0, 1, 1, 1, 1) && !lx_wheel(99, 1, 1, 1, 1));
    printf("%d of %d right\n", total - bad, total); return bad != 0;
}
C
} > $B/t.c; gcc -w -O1 $B/t.c -o $B/t && timeout 20 $B/t
