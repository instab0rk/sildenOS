/* How fast the processor may run, so that the laptop stays cool.
 *
 * The firmware starts the processor with everything allowed: every core may go to its highest speed, which needs several times the power for
 * a little more work, and heats the laptop faster than its fan can cool it. An operating system has to say how much is wanted. Here that is one
 * limit for all cores, from 0 (the speed at which work costs least) to 100 (everything), which goes down when the processor gets warmer than its
 * mode wants, and up again when it is cooler. Below the limit the processor chooses by itself, leaning towards saving.
 *
 * How it is said: on newer Ryzens (Zen 3 and later) with CPPC, as Linux amd-pstate does it in its "active" mode; on older ones with the boost
 * switch and the P-states. Both are registers of every processor thread, so each thread writes its own: power_here(). Nothing here can raise a limit
 * of the firmware or of the processor: those stay below it all, and so does the emergency switch in the processor itself. */
#ifndef POWER_TEST
#include "kernel.h"
void cpuid_(u32 leaf, u32 *out); u64 rdmsr_(u32 m); void wrmsr_(u32 m, u64 v); u64 rdtsc_(void); int cpu_temp(void); void smp_nudge(void); int cooling_on(void); int thread_id(void);
#endif
enum { M_CAP = 0xC00102B0, M_ENABLE, M_CAP2, M_REQ, M_HWCR = 0xC0010015, M_PLIM = 0xC0010061, M_PCTL, M_UNIT = 0xC0010299, M_PKG = 0xC001029B, M_MPERF = 0xE7, M_APERF = 0xE8 };
enum { QUIET, AUTO, FULL }; enum { NONE, PSTATES, CPPC };
static const char *const mname[] = { "quiet", "auto", "full" };
/* ---- the rule. Once every half second. t: a smoothed temperature, rise: how much it has gone up in the last 4 seconds, raw: this moment, all in degrees ---- */
int power_step(int limit, int top, int t, int rise, int raw, int target) {
    int p = t + (rise > 15 ? 15 : rise < -15 ? -15 : rise) * 3 / 2;                     /* where it is going: a laptop needs seconds to show what a change has done */
    if (raw >= 95) limit -= 25; else if (p > target) limit -= 1 + (p - target) / 3; else if (p < target - 3 && t < target) limit += t < target - 15 ? 3 : 1;
    return limit < -30 ? -30 : limit > top ? top : limit;                               /* below 0: slower than is sensible, only for keeping it alive */
}
int power_target(int mode, int battery_) { return mode == FULL ? 85 : (mode == QUIET ? 58 : 68) - (battery_ ? 4 : 0); }
#ifndef POWER_TEST
#ifdef POWER_LIVE                                                               /* tests/vm/power.py: a pretend Ryzen that gets warm */
#include "../../tests/vm/power_live.h"
#endif
#ifndef FILM_LIVE
#define FILM_LIVE 0
#endif
static int past[8], pasti; static int kind, mode = AUTO, inited, limit = 100, lowest, sweet, nominal, highest, pmax, unit, have_e, have_f, soft = -1, ncap; static u64 next_, e_at, f_a, f_m; static u32 e_was; static int mw = -1, mhz = -1, blocked;
static volatile u64 word, word0; static volatile u32 gen, mine;                              /* what every thread writes into its registers, and the number of this change */
int live_on(void);                                                              /* audio.c: Firefox plays something */
static int room(void) { return pc_kind() != 2 ? 0 : mode == FULL ? 3 : 7; }      /* a desktop has a large cooler and nobody's lap under it */
static int target(int battery_) { return power_target(mode, battery_) + room() + (mode == AUTO && live_on() ? 12 - room() : 0); }      /* films are work for the processor, and stutter when it is held back */
int power_hot(int film) { return mode == QUIET || (soft >= 0 && soft > (film && mode == AUTO ? 85 : power_target(mode, 0) + room() + 5) * 8); }      /* pictures of Firefox may come at half the pace; not in a film, unless it is really hot */
/* on every processor thread, also those that run Linux: from smp.c and vm.c. The main core has a word of its own: keys, the pointer, the screen, disks and network all
 * wait for it, so it does not go below the speed that the processor can always hold, however much the others are held back. One core at that speed is a few watts */
void power_here(u32 *seen) {
    u32 g = gen; u64 w = seen == &mine ? word0 : word; if (*seen == g) return;
    if (kind == CPPC) { if (!(rdmsr_(M_ENABLE) & 1)) wrmsr_(M_ENABLE, 1); wrmsr_(M_REQ, w); }
    else if (kind == PSTATES) { u64 h = rdmsr_(M_HWCR), n = w >> 8 & 1 ? h | 1 << 25 : h & ~(u64)(1 << 25); if (n != h) wrmsr_(M_HWCR, n); wrmsr_(M_PCTL, w & 7); }
    *seen = g;
}
u32 power_gen(void) { return gen; }
static int here_(void *a) { power_here((u32 *)&mine); return 1; }
/* Moving pictures: each one is a few milliseconds of work with a pause after it. A processor that chooses by itself sees mostly pauses and slows down, and then the picture comes too late
 * although there is hardly anything to do. So while Firefox plays or draws all the time there is a lowest speed too, never above the limit. Between two pictures the cores sleep as before */
static int film; static u64 film_to; u32 web_pictures(void);
static void film_look(u64 t, int raw) { static u32 was; u32 n = web_pictures(), d = n - was; was = n; if (live_on() || FILM_LIVE || (d >= 8 && d < 1000)) film_to = t + 3000; film = t < film_to && mode != QUIET && raw < 85; }
int power_film(void) { return film; }
/* how fast this core really was while it worked, for "browser report": lx.c asks under its lock */
u64 power_a, power_m; void power_count(void) { static u64 a_[65], m_[65]; int i = thread_id(); u64 a, m; if (!have_f) return; a = rdmsr_(M_APERF); m = rdmsr_(M_MPERF); if (m_[i] && m > m_[i] && a > a_[i]) power_a += a - a_[i], power_m += m - m_[i]; a_[i] = a; m_[i] = m; }
static int perf_of(int l) { return l >= 0 ? sweet + (highest - sweet) * l / 100 : sweet + (sweet - lowest) * l / 30; }
static void tell(int on_battery, int raw) {
    u64 w, w0; int p, keep = mode == QUIET ? (sweet + nominal) / 2 : nominal, lo = film ? nominal * (on_battery ? 5 : 6) / 4 : lowest; if (kind == CPPC) p = perf_of(limit), w = (u64)p | (u64)(lo < p ? lo : p) << 8 | (u64)(mode == FULL || film ? 0x30 : mode == QUIET || on_battery ? 0xD0 : 0x90) << 24;
    else w = limit > 66 ? 0 : (u64)(limit > 35 ? 0 : limit > 10 ? (pmax > 1 ? 1 : pmax) : pmax) | 1 << 8;                      /* boost, no boost, P1, the lowest */
    w0 = w; if (raw < 92) { if (kind == CPPC) { p = perf_of(limit); if (p < keep) p = keep; w0 = (u64)p | (u64)(lo < p ? lo : p) << 8 | (u64)(mode == QUIET ? 0x80 : 0x30) << 24; } else if (w & 7) w0 = 1 << 8; }
    if (w == word && w0 == word0 && gen) return; word = w; word0 = w0; gen++; if (guarded(here_, 0, "the processor's speed") == -1000) { kind = NONE; klog("power: the processor does not take it\n"); }
}
static int find_(void *a) {
    u32 c[4]; u64 v; cpuid_(0, c); if (c[1] != 0x68747541) return 1; cpuid_(0x80000000, c); if (c[0] < 0x80000008) return 1;
    cpuid_(0x80000007, c); have_e = c[3] >> 14 & 1; { u32 d[4]; cpuid_(0x80000008, d); if (d[1] >> 27 & 1) kind = CPPC; else if (c[3] >> 7 & 1) kind = PSTATES; } cpuid_(6, c); have_f = c[2] & 1;
#ifdef POWER_LIVE
    kind = CPPC; have_e = have_f = 1;
#endif
    if (kind == CPPC) { v = rdmsr_(M_CAP); lowest = v & 255; sweet = v >> 8 & 255; nominal = v >> 16 & 255; highest = v >> 24 & 255; if (!lowest || sweet < lowest || nominal < sweet || highest < nominal) { klog("power: odd numbers from CPPC (%x)\n", (u32)v); kind = c[3] >> 7 & 1 ? PSTATES : NONE; } }
    if (kind == PSTATES) { v = rdmsr_(M_PLIM); pmax = v >> 4 & 7; lowest = 1; sweet = 40; nominal = 70; highest = 100; }
    if (have_e) unit = rdmsr_(M_UNIT) >> 8 & 31, e_was = (u32)rdmsr_(M_PKG); return 1;
}
static void cfg_save(const char *state) { char b[60]; int n = snprintf(b, sizeof b, "power=%s\nstate=%s\n", mname[mode], state); if (!sys.readonly) write_note("/system/power.cfg", b); }
static u64 proven_at;
static void start(void) {
    char *t = read_file("/system/power.cfg", 0), v[20]; int i, known = 0; inited = 1; if (t) { if (cfg_get(t, "power", v, 20)) for (i = 0; i < 3; i++) if (!strcmp(v, mname[i])) mode = i; if (cfg_get(t, "state", v, 20)) known = !strcmp(v, "ok") ? 1 : !strcmp(v, "trying") ? 2 : 3; free(t); }
    if (guarded(find_, 0, "the processor's speed") == -1000) kind = NONE;
    if (known >= 2 && kind) { blocked = 1; kind = NONE; if (known == 2) cfg_save("off"); klog("power: left alone, because the PC stopped when this was tried\n"); }      /* as with the touchpad: once is enough */
    else if (kind && !known) { cfg_save("trying"); proven_at = ticks_ms() + 15000; }
    klog("power: %s, %s, levels %d %d %d %d\n", mname[mode], kind == CPPC ? "CPPC" : kind == PSTATES ? "P-states" : "the speed cannot be set", lowest, sweet, nominal, highest); limit = mode == FULL ? 100 : 50; if (kind) { tell(0, 0); smp_nudge(); }
}
static int top_of(void) { int n = kind == CPPC && highest > sweet ? (nominal - sweet) * 100 / (highest - sweet) : 50; return mode == FULL ? 100 : mode == QUIET ? n * 6 / 10 : n + (100 - n) / 2; }      /* auto: half of the boost; quiet: not even the nominal speed */
/* from the main loop */
void power_tick(void) {
    u64 t = ticks_ms(); int raw, fl = 0, b; if (t < next_ || t < 5000 || sys.safemode || sys.installer) return; next_ = t + 500; if (!inited) start(); raw = cpu_temp(); if (raw < 0) raw = temperature(0);
    if (have_e) { u32 e = (u32)rdmsr_(M_PKG); u64 n = rdtsc_(); if (e_at) { u64 us = (n - e_at) * 1000 / tsc_ms(); int x = us ? (int)((((u64)(u32)(e - e_was) * 1000000000ULL) >> unit) / us) : 0; mw = mw < 0 ? x : (mw * 3 + x) / 4; } e_at = n; e_was = e; }
    if (have_f) { u64 a = rdmsr_(M_APERF), m = rdmsr_(M_MPERF); if (f_m && m > f_m && a > f_a) mhz = (int)((a - f_a) * (tsc_ms() / 1000) / (m - f_m)); f_a = a; f_m = m; }
    if (proven_at && t > proven_at) { proven_at = 0; cfg_save("ok"); } if (raw < 0) return; if (soft < 0) for (b = 0; b < 8; b++) past[b] = raw * 8; soft = soft < 0 ? raw * 8 : soft + (raw * 8 - soft) / 4; b = past[pasti]; past[pasti] = soft; pasti = (pasti + 1) & 7; if (!kind) return;
    raw = raw < 0 ? 0 : raw; film_look(t, raw); { int rise = (soft - b) / 8; b = battery(&fl, 0) >= 0 && !(fl & 2); limit = power_step(limit, top_of(), soft / 8, rise, raw, target(b)); } if (limit < 0 && raw < 88 && mode == AUTO && live_on()) limit = 0;      /* a film: not below the speed at which work costs least, unless it is really hot */ if (raw >= 95) ncap++; tell(b, raw);
}
int power_watts10(void) { return mw < 0 ? -1 : (mw + 50) / 100; }
int power_mhz(void) { return mhz; }
int power_mode(void) { return mode; }
static int ghz10(int perf) { return nominal ? (int)(tsc_ms() / 1000) * perf / nominal / 100 : 0; }
void power_show(void) {
    if (mw >= 0) printf(T_SUB "%-12s" T_TEXT "%d.%d W, the whole processor\n", "power", power_watts10() / 10, power_watts10() % 10);
    if (mhz > 0) printf(T_SUB "%-12s" T_TEXT "%d.%d GHz when it works (the main core)\n", "speed", (mhz + 50) / 1000, (mhz + 50) / 100 % 10);
    if (kind == CPPC) { int g = ghz10(perf_of(limit)); printf(T_SUB "%-12s" T_TEXT "%d.%d GHz at the moment, of %d.%d GHz\n", "limit", g / 10, g % 10, ghz10(highest) / 10, ghz10(highest) % 10); }
    else if (kind == PSTATES) printf(T_SUB "%-12s" T_TEXT "%s\n", "limit", limit > 66 ? "none" : limit > 35 ? "no boost" : limit > 10 ? "a lower speed" : "the lowest speed");
    else printf(T_SUB "%-12s" T_TEXT "%s\n", "limit", blocked ? "left alone: the PC stopped when it was tried (power auto tries again)" : "this processor's speed cannot be set: it decides alone");
}
int c_power(int c, char **v) {
    int i, fl = 0, t; if (sys.installer || sys.safemode) { printf("The speed is looked after on the installed system in a normal start.\n"); return 0; } if (!inited) start();
    if (c > 1) { for (i = 0; i < 3 && strcmp(v[1], mname[i]); i++); if (i == 3) { printf("usage: power [auto | quiet | full]\n"); return 1; } mode = i; if (blocked) { blocked = 0; guarded(find_, 0, "the processor's speed"); if (kind) { cfg_save("trying"); proven_at = ticks_ms() + 15000; smp_nudge(); } } else cfg_save(proven_at ? "trying" : "ok"); if (limit > top_of()) limit = top_of(); if (mode == FULL) limit = 100; next_ = 0; power_tick(); }
    t = temperature(0); i = battery(&fl, 0) >= 0 && !(fl & 2); printf(T_SUB "%-12s" T_TEXT "%s\n", "mode", mode == QUIET ? "quiet: cool and silent, slower" : mode == FULL ? "full: as fast as the heat allows" : "auto: quick, but cool"); if (t >= 0) printf(T_SUB "%-12s" T_TEXT "%d\xc2\xb0""C; above %d\xc2\xb0""C the limit goes down%s\n", "processor", t, target(i), i ? " (on battery)" : ""); power_show(); return 0;
}
#endif
