/* What Claude Code may ask sildenOS for: a build that becomes a snapshot, and a restart. Only when "claude build on" was typed here (/system/claude-build.cfg, which no program
 * for Linux sees), and only programs that the command "claude" has started in a terminal: lxfs.c asks ask_may(), which looks at the job a program belongs to. Not the connection
 * with claude.ai/code ("claude connect"), not Firefox, Steam or Discord.
 *     echo build /home/folder what is new > /proc/sildenos/ask     what is in /home/folder/src is copied over /src; then as with the command "build"
 *     echo reboot > /proc/sildenos/ask                             the PC starts anew after 10 seconds. Any key or click stops that
 *     echo stop > /proc/sildenos/ask                               not after all
 *     echo local > /proc/sildenos/active                           Claude is at work, for somebody at this PC (or "remote": from claude.ai/code), for the top bar. Said again within a minute; "off": done.
 *                                                                  Any program in a terminal may say it, also without "claude build on"
 *     cat /proc/sildenos/answer                                    how it went: waiting, working, done, failed, counting or stopped, and what the build said
 * It begins at the prompt (term.c), never while a command runs. The build is a fiber (fiber.c): after each file the others get a turn, if it was at work for some ms. Commands that
 * need /src or the snapshots, and the end of the PC, wait for it: ask_settle(). A new kernel can do whatever a kernel can, as with every build: what protects
 * against a bad one is the snapshot before it, and that nothing starts without a restart, which everybody at the PC sees coming. */
#include "kernel.h"
#include "fiber.h"
enum { LONGEST = 400, SECS = 10 }; static const char *const CFG_ = "/system/claude-build.cfg";
int src_is(const char *name), ed_modified(void), snap_update(const char *note), snap_create(const char *name, const char *note, const char *kernel, int fresh), snap_list(Snap **l), src_diff(int print), copy_tree(const char *a, const char *b, int quiet), guarded(int (*fn)(void *), void *arg, const char *what);
void capture(char **b, size_t *n), capture_stop(void), capture_swap(void), check_break(void), drowse(int us), notify(int col, const char *cmd, const char *title, const char *f, ...), reboot(int type); extern int locked;
static char line_[LONGEST + 1], state_[12] = "nothing", said_[6000]; static volatile int full_, on_ = -1; static u64 end_, seen_; static int own_;
static char what_[LONGEST + 1]; static volatile int busy_, res_; static int in_; static char *text_; static u64 turn_; extern int *nobreak; enum { RUNS = 1, OVER };      /* busy_: RUNS, OVER: done, and not told yet. in_: just now its fiber has the core */

static void answer(const char *s, const char *t) { snprintf(said_, sizeof said_, "%s", t); snprintf(state_, sizeof state_, "%s", s); klog("claude asks: %s%s%s\n", s, *t ? ": " : "", strlen(t) < 200 ? t : "see /proc/sildenos/answer"); }
int ask_on(void) { return on_ == 1; }
/* from a program (lx.c, under its lock): one line. 0: it is taken, otherwise why not */
int ask_put(const char *s, int n) {
    int i; if (on_ != 1) return -1; if (full_ || !strcmp(state_, "working")) return -16; while (n && (u8)s[n - 1] <= ' ') n--; if (!n || n > LONGEST) return -22; for (i = 0; i < n; i++) if ((u8)s[i] < ' ') return -22;
    memcpy(line_, s, n); line_[n] = 0; strcpy(state_, "waiting"); said_[0] = 0; full_ = 1; return 0;
}
static struct { volatile u64 until; volatile int kind; } act_[64];
int ask_active(int j, const char *s, int n) { int k; if (j < 0 || j >= 64) return -22; while (n && (u8)s[n - 1] <= ' ') n--; k = n == 5 && !memcmp(s, "local", 5) ? 1 : n == 6 && !memcmp(s, "remote", 6) ? 2 : n == 3 && !memcmp(s, "off", 3) ? 0 : -1; if (k < 0) return -22; act_[j].until = ticks_ms() + 60000; act_[j].kind = k; return 0; }
/* 1: local, 2: remote, 3: both, 0: no */
int claude_active(void) { int i, r = 0; u64 t = ticks_ms(); for (i = 0; i < 64; i++) if (act_[i].kind && t < act_[i].until) r |= act_[i].kind; return r; }
char *ask_answer(void) { char *o = malloc(sizeof said_ + 200); if (o) snprintf(o, sizeof said_ + 200, "%s\nsildenOS runs as %s%s\n%s%s", on_ == 1 ? state_ : "off: the command \"claude build on\" in sildenOS allows it", sys.snapshot, on_ == 1 && end_ ? ", and restarts soon" : "", said_, *said_ ? "\n" : ""); return o; }

/* the folder has to be one below /home, and has to have a src in it */
static int folder(const char *s, char *o, int n) { int k = 0; while (s[k] && s[k] != ' ') k++; if (k >= n - 8 || strncmp(s, "/home/", 6) || k < 7) return 0; memcpy(o, s, k); o[k] = 0; if (strstr(o, "..") || strchr(o, '\\')) return 0; strcat(o, "/src"); return exists(o) == 2 ? k : 0; }
/* what was changed in /src by hand and is in no snapshot yet is kept as one first, for the copy may write over it */
static int keep_first(void) {
    Snap *l; int i, n, max = 0; char name[32], k[200]; if (own_ || !src_diff(0)) return 1; n = snap_list(&l); for (i = 0; i < n; i++) if (src_is(l[i].name)) { free(l); return 1; }      /* it is in one already, such as the last one built, which nobody has started yet */ for (i = 0; i < n; i++) if (!strncmp(l[i].name, "update", 6) && atoi(l[i].name + 6) > max) max = atoi(l[i].name + 6); free(l);
    if (sys.disk_free < 48 << 20) { printf("Less than 48 MB free: an old snapshot has to go first\n"); return 0; } snprintf(name, sizeof name, "update%d", max + 1); snprintf(k, sizeof k, "/system/snap/%s/kernel.efi", sys.snapshot);
    if (!snap_create(name, "/src before Claude's change", k, 0)) { printf("What was changed in /src by hand could not be kept, so nothing was copied\n"); return 0; } printf("What was changed in /src by hand is kept as %s\n", name); return 1;
}
static int work(void *a) { char f[300]; const char *s = a; int k = folder(s, f, sizeof f); if (!k) { printf("It has to be a folder below /home with a folder src in it\n"); return 0; } s += k; while (*s == ' ') s++; if (!keep_first()) return 0; own_ = 1; if (!copy_tree(f, "/src", 0)) { printf("It could not be copied to /src\n"); return 0; } if (!snap_update(*s ? s : "by Claude Code")) return 0; own_ = 0; return 1; }
/* called where a build, a copy or a comparison is between two files. Elsewhere, and for everybody else, it does nothing */
void breathe(void) { int n; if (!in_ || ticks_ms() - turn_ < 6) return; n = *nobreak; capture_swap(); in_ = 0; fib_yield(); in_ = 1; capture_swap(); *nobreak = n; turn_ = ticks_ms(); }
static void begun_(void *a) { size_t n = 0; fib_doing("a build for Claude Code"); capture_swap(); capture(0, 0); in_ = 1; turn_ = ticks_ms(); res_ = work(what_); in_ = 0; capture(&text_, &n); capture_swap(); busy_ = OVER; }
static void broke_(void *a) { if (in_) capture_stop(), capture_swap(); in_ = 0; own_ = 1; res_ = -1000; text_ = 0; busy_ = OVER; }
/* before something that needs /src, the snapshots, or the end of the PC */
void ask_settle(void) { u64 t = ticks_ms(); if (busy_ != RUNS || fib_on()) return; printf(T_SUB "One moment, a build for Claude Code is going on ..." T_TEXT "\n"); redraw(); while (busy_ == RUNS && ticks_ms() - t < 60000) { check_break(); if (!fib_run()) drowse(1000); } }
static void build_(const char *s) {
    Fib *f; strcpy(state_, "working"); strcpy(what_, s); text_ = 0; busy_ = RUNS; notify(C_TEXT, "", "Claude Code", "A new version of sildenOS is being built, in the background"); redraw();
    f = fib_go_big(begun_, 0, 4 << 20); if (f) fib_dead(f, broke_); else broke_(0);
}
static void built_(void) {
    char *t = text_, *q, *o; int r = res_; text_ = 0; busy_ = 0;
    for (q = o = t; q && *q; q++) if (*q == '\033') { while (q[1] && !isalpha((u8)*q)) q++; } else if (*q == '\n' || (u8)*q >= ' ') *o++ = *q; if (t) *o = 0;      /* without its colors */
    answer(r == 1 ? "done" : "failed", t ? strlen(t) > 5900 ? t + strlen(t) - 5900 : t : "the build crashed"); free(t);
    notify(r == 1 ? C_OK : C_BAD, "snap", "Claude Code", r == 1 ? "The new version is a snapshot now, and starts with the next restart" : "The build failed. What runs stays as it is"); redraw();
}
static void stop_(const char *why) { end_ = 0; answer("stopped", why); set_status(C_TEXT, "No restart: %s", why); invalidate(); redraw(); }
/* from the prompt, when a key or a click came: 1: it was for us */
int ask_key(void) { if (!end_) return 0; stop_("somebody at the PC stopped it"); return 1; }
int ask_wait(int w) { int most = end_ ? 200 : busy_ ? 100 : on_ == 1 ? 1000 : -1; return most < 0 || (w >= 0 && w < most) ? w : most; }
void ask_tick(void) {
    u64 t = ticks_ms(); char l[LONGEST + 1]; if (on_ < 0) on_ = !sys.safemode && !sys.installer && exists(CFG_) == 1;
    if (end_) { if (t - seen_ > 4000 || locked) { stop_("the countdown could not be seen all the time"); return; } seen_ = t; if (t >= end_) { end_ = 0; klog("claude asks: the restart\n"); reboot(0); } redraw(); }
    if (busy_ == OVER) built_(); if (!full_ || busy_) return; strcpy(l, line_); full_ = 0; if (on_ != 1) return; klog("claude asks: %s\n", l); if (sys.readonly) { answer("failed", "this disk is read-only"); return; }
    if (!strncmp(l, "build ", 6)) { if (end_) stop_("a new version is built first"); build_(l + 6); }
    else if (!strcmp(l, "stop")) { if (end_) stop_("Claude Code took it back"); else answer("stopped", "nothing was going on"); }
    else if (!strcmp(l, "reboot")) { if (ed_modified()) answer("failed", "the editor has changes that are not saved"); else if (locked) answer("failed", "the screen is locked, so nobody would see the countdown"); else { answer("counting", "10 seconds"); seen_ = ticks_ms(); end_ = seen_ + SECS * 1000; audio_blip(1); redraw(); } }
    else answer("failed", "only build, reboot and stop can be asked for");
}
void ask_draw(void) {                                                /* in redraw(), over everything */
    int s, w = 60; u64 t = ticks_ms(); Rect r; if (!end_) return; s = end_ > t ? (int)((end_ - t + 999) / 1000) : 0; if (w > sys.cols - 2) w = sys.cols - 2; r = rect((sys.cols - w) / 2, sys.rows / 2 - 3, w, 7); fill(r, ' ', C_TEXT, C_NODE); box(r, C_GW, C_NODE, 0);
    text(r.x + 3, r.y + 2, C_HI, C_NODE, "This PC restarts in %d seconds", s); text(r.x + 3, r.y + 3, C_TEXT, C_NODE, "You allowed that in Claude Code. Save what is open."); text(r.x + 3, r.y + 4, C_GW, C_NODE, "Any key or click stops it.");
}
int c_claude_build(const char *w) {
    Key k; if (on_ < 0) ask_tick(); if (!strcmp(w, "off")) { if (exists(CFG_) == 1) remove_path(CFG_); on_ = 0; full_ = 0; end_ = 0; printf("Claude Code can ask for nothing any more.\n"); return 0; }
    if (!strcmp(w, "on")) {
        if (on_ == 1) { printf("It is on already.\n"); return 0; } if (sys.safemode || sys.installer || sys.readonly) { printf("Not here.\n"); return 1; }
        printf("Then Claude Code, when you start it in a terminal here, can\n  - copy files from /home to /src, build sildenOS from them and keep that as a snapshot\n  - ask for a restart, which you see for 10 seconds and can stop with any key\n" T_GW "A version it has built can do everything on this PC once it was started." T_TEXT "\nAllow it? y/n "); redraw();
        k = getkey(60000); printf("\n"); if (k.ch != 'y' && k.ch != 'Y') { printf("It stays off.\n"); return 1; } if (!write_file(CFG_, "on\n", 3)) { printf(T_BAD "That could not be saved" T_TEXT "\n"); return 1; } on_ = 1; printf(T_OK "On." T_TEXT " claude build off ends it.\n"); return 0;
    }
    printf("Claude Code %s. " T_HI "claude build on" T_TEXT ", " T_HI "claude build off" T_TEXT "\n", on_ == 1 ? "may build sildenOS and ask for a restart" : "may not build sildenOS"); return 0;
}
