/* Discord sees a screen. It asks as programs for Linux do, by the "portal" and PipeWire, and both are small programs of ours here (linux/share): silden-portal hears the question and writes "ask" to /dev/share, and sildenOS
 * asks you which screen it may be. Only after your answer there is a picture to be had: a copy of that one screen in memory, which Discord maps from /dev/share, for reading only. blt() in screen.c, where everything passes that is drawn,
 * writes into the copy too (share_tap). SHARING stands in the top bar all the time; a click there ends it. The copy is wiped when it ends.
 * /dev/share is there only for Discord's programs (lxfs.c). What is read from it: "asked", "no", "yes 5120 1440" or "off".
 * The first page of the copy: a sign, a number that changes with each change of the picture, width, height, and 1 while it goes on. Tests: linux/share/test.sh */
#include "kernel.h"
#include "box.h"
#include "lx.h"
enum { OFF, ASKED, NO, ON }; static volatile int st, want; enum { ASK = 1, STOP = 2 }; static int screen_, opened_; static u64 asked_at, cap; static u32 *mem; static volatile int maps;      /* maps: how many programs have it; changed only with the layer's lock */
void *share_g; u32 *share_px; int share_w, share_h; u32 *share_seq;                       /* for share_tap(): the screen that is copied, and where to */
void *share_disp(int i, int *w, int *h); int web_on_(int k), win_open(const char *name, const char *arg); const char *win_name(void); extern int tray_on, locked;
extern u32 late_n, late_most; extern u64 late_sum; int share_due(void);      /* lxsock.c, screen.c */
int share_state(void) { return st; } int share_screen(void) { return screen_; }

/* ---- for the programs of Discord, on any thread (lx.c) ---- */
int share_say(const char *s, int n) { if (n >= 3 && !strncmp(s, "ask", 3)) { st = ASKED; want = ASK; } else if (n >= 4 && !strncmp(s, "stop", 4)) { want = STOP; } else return -EINVAL; return n; }
int share_read(char *o, int n) { int s = st; return s == ON ? snprintf(o, n, "yes %d %d\n", share_w, share_h) : snprintf(o, n, "%s\n", s == ASKED ? "asked" : s == NO ? "no" : "off"); }
Node *share_node(u64 n) { Node *d; if (st != ON || !mem || n > ((4096 + (u64)share_w * share_h * 4 + 4095) & ~4095ULL) || !(d = calloc(1, sizeof *d))) return 0; d->refs = 1; d->kind = N_DEV; d->size = n; d->mode = 0444; d->no = (u64)mem; d->path = strdup("/dev/share"); maps++; return d; }
int share_fill(Mm *m, u64 a, Node *n) { u64 k, *t; mm_quiet(m); for (k = 0; k < n->size; k += 4096, a += 4096) { if (!(t = mm_pte(m, a, 1))) return 0; *t = (n->no + k) | 5 | P_DEV | 0x200 | 1ull << 63; } return 1; }      /* to be read, never to be written or run */
int share_unmap(Node *n) { if (!n->path || strcmp(n->path, "/dev/share")) return 0; maps--; free(n->path); free(n); return 1; }

/* ---- the main core ---- */
static void end_(const char *why) { int was = st; share_px = 0; share_g = 0; st = OFF; if (mem) { mem[4] = 0; mem[1]++; if (was == ON) memset((u8 *)mem + 4096, 0, (u64)share_w * share_h * 4); } if (was == ON) klog("share: ended, %s. %u changes; what Discord sent waited %u us for the main core, at most %u\n", why, mem[1], late_n ? (u32)(late_sum / late_n) : 0, late_most), set_status(C_TEXT, "Discord does not see the screen any more"), redraw(); }
static int begin_(int i) {
    int w, h; void *g = share_disp(i, &w, &h); u64 n; if (!g || w < 16 || h < 16) return 0; n = 4096 + (u64)w * h * 4; if (n > cap) { if (mem && !maps) page_free(mem, cap); cap = 0; if (!(mem = page_alloc(n))) return 0; cap = n; }      /* an old one that a program still has stays */
    memset(mem, 0, n); mem[0] = 0x31524853; mem[2] = w; mem[3] = h; mem[4] = 1; screen_ = i; share_w = w; share_h = h; share_seq = mem + 1; share_g = g; share_px = mem + 1024; late_n = late_most = 0; late_sum = 0; __asm__("mfence"); st = ON; if (tray_on && !strcmp(win_name(), "share")) tray_on = 0; klog("share: Discord sees screen %d, %dx%d\n", i + 1, w, h); invalidate(); redraw(); return 1;
}
void share_tick(void) {
    int w, h, q = want; static u64 said; if (q) want = 0; if (share_due()) redraw(); if (st != ON) said = ticks_ms(); else if (ticks_ms() - said > 10000) said = ticks_ms(), klog("share: %u changes; packets waited %u us, at most %u\n", mem[1], late_n ? (u32)(late_sum / late_n) : 0, late_most), late_n = late_most = 0, late_sum = 0; if (q == STOP) end_("Discord has stopped"); if (q == ASK) { if (share_px) { share_px = 0; share_g = 0; mem[4] = 0; } st = ASKED; asked_at = ticks_ms(); opened_ = !locked && win_open("share", ""); if (!opened_) st = NO; else redraw(); }
    if (st == ASKED && !q && (!tray_on || strcmp(win_name(), "share") || ticks_ms() - asked_at > 120000)) st = NO, klog("share: no screen was chosen\n");
    if (st == ON && (share_disp(screen_, &w, &h) != share_g || w != share_w || h != share_h)) end_("the screen has changed"); if (st != OFF && !web_on_(2)) end_("Discord is closed");
}
int c_share(int c, char **v) {
    if (c > 1 && !strcmp(v[1], "stop")) { if (st != ON) printf("No screen is shared.\n"); else end_("you have stopped it"); return 0; }
    if (c > 2 && !strcmp(v[1], "screen")) { if (st != ASKED) { printf("Nobody has asked for a screen. In Discord: the button for sharing the screen, in a call.\n"); return 1; } if (!begin_(atoi(v[2]) - 1)) { st = NO; printf(T_BAD "That screen cannot be shared." T_TEXT "\n"); return 1; } return 0; }
    if (st == ON) printf("Discord sees screen %d. " T_HI "share stop" T_TEXT " ends that.\n", screen_ + 1); else printf("No screen is shared. Discord asks for one when you share in a call.\n"); return c > 1;
}
