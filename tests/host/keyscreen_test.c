/* Two screens, a game on one and a terminal on the other: who gets a key that is pressed while the other screen is being drawn? tests/host/keyscreen_test.sh */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef unsigned char u8; typedef unsigned u32; typedef unsigned long long u64; typedef void (*DrawFn)(void); typedef struct { char name[16]; DrawFn draw; void *ctx; } Tab; static struct { Tab tabs[8]; } sys;
enum { WEB_, STEAM_, DISCORD_, PROG_, SEATS, VIEWS = 6 }; static u8 downs[SEATS][256]; static int seens[SEATS] = { 1, 1, 1, 1 }, firefox_, steam_game, screen_hold, in_other, screen_ = 0, at_[2], to_game, to_term; int locked, tray_on, seat_; static const char *const tabs_[SEATS] = { "WEB" };
static void vdraw(void) { } static void ldraw(void) { } static void sdraw(void) { } static void ddraw(void) { } static void pdraw(void) { } static void term(void) { } static int tile_front(void) { return at_[screen_]; } static int web_on_(int k) { return 1; } static int tiles_big(void) { return !screen_; } static void web_front(int k, int v) { }
static void web_input_to(int k, int d, int t, int c, int v) { if (t == 1 && v) to_game++; } static void key_note(int c, int on) { } static int kbd_waits(void) { return 0; } static u64 ticks_ms(void) { return 0; } void gesture_typed(u64 t) { } static void set_status(int c, const char *s, ...) { } enum { C_SUB };
#ifndef OLD
#include "who.h"
#endif
#include "scan.h"
static void press(int sc) { if (!linux_scan(sc, 0, 0)) to_term++; linux_scan(sc, 0, 1); }
static void swap_(int k); static int every; static void swap_(int k) { if (every) press(0x1E); screen_ ^= 1; if (every) press(0x1E); }
#include "swap.h"
static int bad; static void must(int x, const char *w) { if (!x) printf("WRONG: %s (game %d, terminal %d)\n", w, to_game, to_term), bad++; } static void fresh(void) { to_game = to_term = 0; }
static void paint(void) { in_other = 1; side_swap(0); press(0x11); press(0x1F); side_swap(0); in_other = 0; }
int main(void) {
    int i; sys.tabs[1].draw = sdraw; sys.tabs[2].draw = term; at_[0] = 1; at_[1] = 2; steam_game = 1; every = 1;
    screen_ = 0; fresh(); for (i = 0; i < 100; i++) press(0x11), paint(); must(to_game == 700 && !to_term, "typed in the game");
    screen_ = 1; fresh(); for (i = 0; i < 100; i++) press(0x11), paint(); must(!to_game && to_term == 700, "typed in the terminal");
    /* the keys really go over to the other screen: after that it gets them */
    side_swap(0); fresh(); press(0x11); must(to_game == 1 && !to_term, "gone over"); side_swap(0); fresh(); press(0x11); must(!to_game && to_term == 1, "and back");
    locked = 1; fresh(); screen_ = 0; paint(); must(!to_game, "locked"); locked = 0;
    printf(bad ? "%d WRONG\n" : "ALL PASSED\n", bad); return bad != 0;
}
