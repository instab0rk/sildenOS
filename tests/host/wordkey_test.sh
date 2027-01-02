#!/bin/bash
# What programs in a terminal get for Ctrl and Shift with arrows, Backspace and Del (key() in src/kernel/lx.c): tests/host/wordkey_test.sh
cd "$(dirname "$0")/../.."; B=$(mktemp -d); trap 'rm -rf "$B"' EXIT
{ cat <<'C'
#include <stdio.h>
#include <string.h>
typedef unsigned char u8; typedef unsigned u32; typedef struct { int key, ch, shift, ctrl, alt, logo; } Key; enum { K_UP = 1, K_DOWN, K_LEFT, K_RIGHT, K_HOME, K_END, K_INS, K_DEL, K_PGUP, K_PGDN, K_ESC };
static struct { u32 iw, ir, iflag, lflag; int sig, eof, claude; u8 cc[20]; } job[2]; static struct { int appk; } ui[2]; static int uj, nedit; static char edit[3000], got[200]; static int n_;
#define T0 (job[uj])
static void typed(const char *s, int n) { memcpy(got + n_, s, n); n_ += n; } static void echo(const char *s, int n) {} static void con_write(const char *s, int n) {} static int utf8_put(char *b, int c) { b[0] = c; return 1; }
C
awk '/^static void key\(Key k\)/{f=1} /^int utf8_next/{exit} f' src/kernel/lx.c
cat <<'C'
static int bad; static void is(const char *w, int claude, int key_, int ch, int shift, int ctrl, const char *want) { Key k = { key_, ch, shift, ctrl }; n_ = 0; memset(got, 0, 200); T0.claude = claude; key(k); { int ok = !strcmp(got, want); bad += !ok; printf("  %s  %s%s\n", ok ? "ok  " : "FAIL", w, claude ? " (Claude Code)" : ""); } }
int main(void) { T0.cc[2] = 127; T0.cc[0] = 3; T0.cc[1] = 28; T0.iflag = 0; int c; for (c = 0; c < 2; c++) { is("Ctrl+Left", c, K_LEFT, 0, 0, 1, "\033[1;5D"); is("Shift+Right", c, K_RIGHT, 0, 1, 0, "\033[1;2C"); is("Ctrl+Shift+Left", c, K_LEFT, 0, 1, 1, "\033[1;6D"); is("Shift+Home", c, K_HOME, 0, 1, 0, "\033[1;2H"); is("Del", c, K_DEL, 0, 0, 0, "\033[3~"); is("Backspace", c, 0, 8, 0, 0, "\177"); is("Ctrl+Del", c, K_DEL, 0, 0, 1, c ? "\033d" : "\033[3;5~"); is("Ctrl+Backspace", c, 0, 8, 0, 1, c ? "\027" : "\b"); is("Ctrl+PgUp", c, K_PGUP, 0, 0, 1, "\033[5;5~"); is("Esc", c, K_ESC, 0, 1, 0, "\033"); }
    puts(bad ? "FAILED" : "ALL PASSED"); return bad; }
C
} > $B/t.c; gcc -w -O1 $B/t.c -o $B/t 2>&1 | head; $B/t
