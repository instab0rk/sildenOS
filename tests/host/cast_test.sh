#!/bin/bash
# Sharing a screen with Discord, the kernel's side (src/kernel/cast.c, share_tap in screen.c), without sildenOS: nothing is copied before a screen was chosen, only that screen, and nothing stays afterwards. tests/host/cast_test.sh
cd "$(dirname "$0")/../.."; B=$(mktemp -d); trap 'rm -rf "$B"' EXIT
cat > $B/kernel.h <<'X'
#pragma once
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
typedef unsigned char u8; typedef unsigned u32; typedef unsigned long long u64; enum { C_TEXT, N_DEV = 4 }; typedef struct Node { int refs, kind; u64 size, no; u32 mode; char *path; } Node; typedef struct { u64 pte[8000]; } Mm;
#define P_DEV 0x400ULL
#define T_BAD ""
#define T_TEXT ""
#define T_HI ""
void klog(const char *f, ...), set_status(int c, const char *f, ...), redraw(void), invalidate(void), *page_alloc(size_t n), page_free(void *p, size_t n), mm_quiet(Mm *m); u64 *mm_pte(Mm *m, u64 a, int make), ticks_ms(void);
X
cp $B/kernel.h $B/box.h; cp $B/kernel.h $B/lx.h; cp src/kernel/cast.c $B/cast_part.h
{ echo '#include "cast_part.h"'; echo 'typedef struct { int a; } Cell; static struct { int fh, rows, cols; } sys = { 4, 10, 8 }; static Cell cells_[80]; static void *gop; u32 late_n, late_most; u64 late_sum;'; grep -h '^static int share_wait' src/kernel/screen.c; echo 'static Cell *shown = cells_;'; grep -hE '^(static void share_tap|static void share_begin|int share_due)\(' src/kernel/screen.c; cat <<'C'
static int bad, total, on = 1, win, lockd, G1, G2, W1 = 64, H1 = 40; static u64 clock_ = 1000; int tray_on, locked; static Mm mm;
void klog(const char *f, ...) {} void set_status(int c, const char *f, ...) {} void redraw(void) {} void invalidate(void) {} void *page_alloc(size_t n) { return aligned_alloc(4096, (n + 4095) & ~4095); } void page_free(void *p, size_t n) { free(p); } void mm_quiet(Mm *m) {} u64 *mm_pte(Mm *m, u64 a, int k) { return &m->pte[a >> 12]; } u64 ticks_ms(void) { return clock_ += 10; }
void *share_disp(int i, int *w, int *h) { if (i < 0 || i > 1) return 0; *w = i ? 32 : W1; *h = i ? 20 : H1; return i ? &G2 : &G1; } int web_on_(int k) { return on; } int win_open(const char *n, const char *a) { win = !strcmp(n, "share"); tray_on = 4; return 1; } const char *win_name(void) { return win ? "share" : "menu"; }
static void is(const char *w, int ok) { total++; bad += !ok; fprintf(stderr, "  %s  %s\n", ok ? "ok  " : "FAIL", w); } static int says(const char *s) { char b[60]; share_read(b, 60); return !strcmp(b, s); } static void sh(const char *a, const char *b) { char *v[] = { "share", (char *)a, (char *)b }; c_share(b ? 3 : 2, v); }
int main(void) {
    static u32 px[200 * 100]; int i, n; Node *d; for (i = 0; i < 20000; i++) px[i] = i + 1; freopen("/dev/null", "w", stdout);
    is("nobody has asked: no screen can be shared", (sh("screen", "1"), says("off\n")) && !share_node(4096) && !share_px); share_say("ask", 3); is("a question", says("asked\n")); share_tick(); is("the window is open, and there is no picture yet", win && says("asked\n") && !share_px && !share_node(4096));
    tray_on = 0; share_tick(); share_tick(); is("the window is closed: no", says("no\n") && !share_px); share_say("ask", 3); share_tick(); sh("screen", "9"); is("a screen that is not there: no", says("no\n"));
    share_say("ask", 3); share_tick(); sh("screen", "1"); is("screen 1", says("yes 64 40\n") && share_g == &G1 && !tray_on && share_screen() == 0); is("for reading, and not more than there is", !share_node(4096 + 64 * 40 * 4 + 8192) && (d = share_node(4096 + 64 * 40 * 4)) != 0);
    share_fill(&mm, 0, d); is("  never to be written or run", (mm.pte[1] & (2 | 0x200 | 1ull << 63 | 5)) == (0x200 | 1ull << 63 | 5)); n = mem[1]; share_tap(px, 2, 10, 5, 20, 3); is("what is drawn is in the copy", share_px[5 * 64 + 10] == 1 && share_px[7 * 64 + 29] == 60 && !share_px[5 * 64 + 30] && !share_px[8 * 64 + 10] && mem[1] == n + 1);
    share_tap(px, 2, 50, 38, 40, 10); share_tap(px, 2, -5, -2, 10, 4); share_tap(px, 2, 100, 100, 5, 5); is("over the edges nothing is written", share_px[38 * 64 + 63] == 14 && share_px[39 * 64 + 63] == 54 && share_px[0] == 26 && !share_px[40 * 64 - 64]); share_tap(px + 7, 0, 0, 20, 64, 1); is("one colour", share_px[20 * 64] == 8 && share_px[20 * 64 + 63] == 8);
    gop = &G1; share_begin(); is("a picture at the right time is copied", !share_wait); n = mem[1]; clock_ -= 10; share_begin(); share_tap(px, 2, 0, 24, 64, 4); is("the next one comes too soon: it is left out, and noted", share_wait && mem[1] == n && share_left && !share_px[24 * 64] && share_miss[6] && !share_miss[5] && !share_miss[7]); share_wait = 0; clock_ += 20; is("it is due", share_due()); share_begin(); is("  its rows are drawn again, no others", !share_wait && !share_left && cells_[6 * 8].a == -1 && cells_[6 * 8 + 7].a == -1 && !cells_[5 * 8 + 7].a && !cells_[7 * 8].a && !share_due());
    share_say("stop", 4); share_tick(); for (i = n = 0; i < 64 * 40; i++) n += mem[1024 + i] != 0; is("it stops: nothing is left in the copy", says("off\n") && !n && !mem[4] && !share_px);
    share_unmap(d); share_say("ask", 3); share_tick(); sh("screen", "1"); W1 = 80; share_tick(); is("another resolution ends it", says("off\n")); share_say("ask", 3); share_tick(); sh("screen", "2"); on = 0; share_tick(); is("Discord is closed: it ends", says("off\n") && !share_px); on = 1; locked = 1; share_say("ask", 3); share_tick(); is("nobody is there, the PC is locked: no", says("no\n")); locked = 0; share_say("ask", 3); share_tick(); clock_ += 200000; share_tick(); is("no answer for two minutes: no", says("no\n")); is("other words are refused", share_say("yes", 3) < 0);
    fprintf(stderr, "%d of %d right\n", total - bad, total); return bad != 0; }
C
} > $B/t.c; gcc -w -g -O1 -I$B $B/t.c -o $B/t && timeout 20 $B/t
