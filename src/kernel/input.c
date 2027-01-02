/* Keyboard. UEFI only knows the US layout, so other layouts are mapped back from the US character. */
#include "kernel.h"
static EFI_CONINEX *ex; static EFI_EVENT timer;

/* pairs: US character, wanted character */
static const char no_map[] = "`|~§@\"$¤^&&/*(())=-+_?=\\+`[å{Å]¨}^;ø:Ø'æ\"Æ\\'|*<;>:/-?_";
static const char no_altgr[] = "2@3£4$7{8[9]0}=´]~e€,<.>\\<";
/* Apple's: what differs from no. Left of Z is the key that a US keyboard has left of 1; with Option and Shift come { } and the backslash */
static const char mac_map[] = "`<~>@\"$$^&&/*(())=-+_?=´+`[å{Å]¨}^;ø:Ø'æ\"Æ\\@|*<;>:/-?_";
static const char mac_altgr[] = "3£4€6§7|8[9]&\\*{(}]~\\'";
static const struct { const char *name, *map, *altgr; } maps[] = {{ "us", "", "" }, { "no", no_map, no_altgr }, { "no-mac", mac_map, mac_altgr }};
static int map;
int utf8_next(const char **s);

int set_keymap(const char *n) { int i; if (!stricmp(n, "mac")) n = "no-mac"; for (i = 0; i < 3; i++) if (!stricmp(n, maps[i].name)) { map = i; strcpy(sys.keymap, maps[i].name); return 1; } return 0; }
static int look(const char *m, int c) { while (*m) { int a = utf8_next(&m), b = utf8_next(&m); if (a == c) return b; } return 0; }

#ifndef BOOTMGR
void outb_(int port, int v); int inb_(int port);
static int kbc_wait_in(void) { int i; for (i = 0; i < 100000; i++) if (!(inb_(0x64) & 2)) return 1; return 0; }
static int kbc_ack(void) { int i; for (i = 0; i < 200000; i++) if (inb_(0x64) & 1) return inb_(0x60) == 0xFA; return 0; }
static void fast_repeat(void) {
    u64 old; int s = inb_(0x64), i;
    if (s == 0xFF) return;                                         /* no keyboard controller */
    old = BS->RaiseTPL(31);                                        /* the firmware's own keyboard driver must not read our answers */
    for (i = 0; i < 16 && (inb_(0x64) & 1); i++) inb_(0x60);
    if (kbc_wait_in()) { outb_(0x60, 0xF3); if (kbc_ack() && kbc_wait_in()) { outb_(0x60, 0x00); kbc_ack(); } }
    BS->RestoreTPL(old);
}
#endif
#ifndef BOOTMGR
void kbd_fast_repeat(void) { fast_repeat(); }                 /* kbd.c, once it is known that this is not the installer */
#endif
void input_init(void) {
    ex = proto(ST->ConInH, (EFI_GUID)G_CONINEX);
    BS->CreateEvent(0x80000000, 0, 0, 0, &timer);
    set_keymap("us");
}
int kbd_layout_no(void) { return map != 0; } int kbd_layout_mac(void) { return map == 2; }
#ifndef BOOTMGR
int kbd_get(Key *k); EFI_EVENT kbd_event(void);
#else
static int kbd_get(Key *k) { return 0; } static EFI_EVENT kbd_event(void) { return 0; }
#endif
static int try_key(Key *k) {
    EFI_KEYEX e; int c, r;
    memset(k, 0, sizeof *k); memset(&e, 0, sizeof e);
#ifndef BOOTMGR
    { int testlink_key(Key *k); if (testlink_key(k)) return 1; }
#endif
    if (kbd_get(k)) return 1;                               /* the built-in keyboard, read by kbd.c */
    if (ex) { if (EFI_ERR(ex->ReadKeyEx(ex, &e))) return 0; }
    else if (EFI_ERR(ST->ConIn->ReadKey(ST->ConIn, &e.Key))) return 0;
    if (!e.Key.ScanCode && !e.Key.UnicodeChar) return 0;
    if (e.Shift & 0x80000000) { k->shift = (e.Shift & 3) != 0; k->ctrl = (e.Shift & 12) != 0; k->alt = (e.Shift & 0x30) != 0; k->logo = (e.Shift & 0xC0) != 0; }
    c = e.Key.UnicodeChar;
    if (e.Key.ScanCode) { k->key = e.Key.ScanCode <= 0x16 ? e.Key.ScanCode : e.Key.ScanCode == 0x17 ? K_ESC : e.Key.ScanCode == 0x7F ? K_MUTE : e.Key.ScanCode == 0x80 ? K_VOLUP : e.Key.ScanCode == 0x81 ? K_VOLDOWN : K_NONE; return k->key != 0; }
    if (c == 13 || c == 10) c = '\n';
    else if (c == 27) { k->key = K_ESC; return 1; }
    else if (c < 32 && c != 8 && c != 9) { c += 96; k->ctrl = 1; }                    /* control code from a simple keyboard */
    else if (c > 32) {
        if ((e.Shift & 0x10) && (r = look(maps[map].altgr, c))) { c = r; k->alt = k->ctrl = 0; }
        else if ((!k->ctrl || !isalnum(c)) && (r = look(maps[map].map, c))) c = r;
    }
    if (k->ctrl) c = tolower(c);
    k->ch = c;
    return 1;
}
void flush_keys(void) { Key k; while (try_key(&k)); }
u64 last_key_at;
#ifndef BOOTMGR
#define POINTER_TYPED(k) pointer_typed()                      /* typing hides the pointer */
#else
#define POINTER_TYPED(k)
#endif
/* text cursors: solid for 600 ms after any key (so it can be followed while moving), then blinking */
int cursor_shown(void) {
#ifndef BOOTMGR
    if (tile_back) return 0;
#endif
    { u64 t = ticks_ms(), d = t - last_key_at; return d < 600 || ((d - 600) / 500 & 1) == 0; }
}
#ifndef BOOTMGR
void page_tick(void); int probe_active(void); void http_go(void); int http_active(void); int fib_run(void); void net_poll(void); static int loading, due;
#endif
#ifndef BOOTMGR
void lock_tick(void); void log_tick(void); void vm_poll(void); int web_awake(void); void web_rest(int ms); int lxnet_busy(void); void linux_tick(void); int lx_terms(void), lx_terms_on(int busy), term_waits(void);
#endif
#ifndef BOOTMGR
/* into the log (the command log): what kept the main core from keys and the screen */
static struct { const char *what; u32 now, was; u64 sum, then; } steps[16]; static u64 steps_at;
void slow_step(const char *what, u64 since) {
    static int n; u64 t = ticks_us(); u32 ms; int i; since = t > since ? t - since : 0; ms = (u32)(since / 1000); t /= 1000; if (t - steps_at > 30000) { for (i = 0; i < 16; i++) steps[i].was = steps[i].now, steps[i].now = 0; steps_at = t; }
    for (i = 0; i < 16; i++) { if (!steps[i].what) steps[i].what = what; if (steps[i].what == what || !strcmp(steps[i].what, what)) { steps[i].sum += since; if (ms > steps[i].now) steps[i].now = ms; break; } }
    if (ms >= 100 && n < 60) { n++; klog("slow: %s took %d ms\n", what, (int)ms); }
}
void steps_line(char *o, int n) { int i, l = 0; snprintf(o, n, "nothing took long"); for (i = 0; i < 16 && steps[i].what && l < n - 60; i++) { u32 k = steps[i].now > steps[i].was ? steps[i].now : steps[i].was; if (k >= 3) l += snprintf(o + l, n - l, "%s%s %u ms", l ? ", " : "", steps[i].what, k); } }      /* the longest of each in the last half minute or two */
/* the first two minutes after the start, for the command lag: how busy the main core was, and with what; the other threads; the heat */
static char lags[5][420]; static u64 lag_at, lag_busy, lag_t; static int nlag; static const u8 lag_s[] = { 5, 15, 30, 60, 120 };
void lag_start(void) { int i; lag_at = lag_t = ticks_ms(); lag_busy = main_busy_ms(); for (i = 0; i < 16; i++) steps[i].then = steps[i].sum; }
static void lag_tick(void) {
    static u64 at; static u32 load, n; u64 t = ticks_ms(), b; int i, j, l, others = 0, any = 0; char *o; if (!lag_at || nlag >= 5) return; if (t - at > 500) { at = t; for (i = 1; i <= smp_count(); i++) others += smp_load(i); load += others; n++; } if (t - lag_at < lag_s[nlag] * 1000) return;
    o = lags[nlag]; b = main_busy_ms(); l = snprintf(o, 420, "%d to %d s: main core busy %d%%, the others together %d%%, %d\xc2\xb0""C.", nlag ? lag_s[nlag - 1] : 0, lag_s[nlag], (int)((b - lag_busy) * 100 / (t - lag_t + 1)), n ? (int)(load / n) : 0, temperature(0));
    for (j = 0; j < 5; j++) { int best = -1; u64 most = (t - lag_t) * 10; for (i = 0; i < 16 && steps[i].what; i++) if (steps[i].sum - steps[i].then > most) most = steps[i].sum - steps[i].then, best = i; if (best < 0) break; l += snprintf(o + l, 420 - l, "%s %s %d%%", any++ ? "," : "", steps[best].what, (int)(most / 10 / (t - lag_t + 1))); steps[best].then = steps[best].sum; }
    klog("lag: %s\n", o); nlag++; lag_t = t; lag_busy = b; load = n = 0; for (i = 0; i < 16; i++) steps[i].then = steps[i].sum;
}
void clocks_line(char *o, int n); const char *boot_how(void); int c_lag(int c, char **v) { int i; char t[700]; if (*boot_how()) printf("The splash screen: %s\n", boot_how()); printf("Since the start, and what the main core did (it also draws and answers keys):\n"); for (i = 0; i < nlag; i++) printf("%s\n", lags[i]); if (nlag < 5) printf(T_SUB "%s" T_TEXT "\n", "More comes within two minutes after the start."); steps_line(t, sizeof t); printf("The longest just now: %s\n", t); clocks_line(t, sizeof t); printf("The clocks of the cores: %s\n", t); return 0; }
void usbhid_tick(void); void testlink_tick(void); int testlink_busy(void);
#define STEP(what, x) { u64 t0_ = ticks_us(); x; slow_step(what, t0_); }
#else
#define STEP(what, x) { x; }
#endif
Key getkey(int ms) {
    Key k; u64 end = ms < 0 ? 0 : ticks_ms() + ms; EFI_EVENT ev[16]; u64 i; int nev = 2, most = 100;
    ev[0] = ex ? ex->WaitForKeyEx : ST->ConIn->WaitForKey; ev[1] = timer;
    if ((ev[2] = kbd_event())) nev = 3;
#ifndef BOOTMGR
    if (!sys.safemode) {                                        /* safe mode and the installer: no pointer at all */
        if (pointer_poll(&k)) { last_key_at = ticks_ms(); return k; }   /* also starts the pointer on the first call */
        if ((ev[nev] = pointer_event())) nev++;
        nev += pointer_events(ev + nev, 16 - nev);
    }
#endif
    for (;;) {
        u64 t;
        check_break(); STEP("the network", net_tick());
#ifndef BOOTMGR
        STEP("the log", lock_tick(); log_tick(); { void claude_tick(void); claude_tick(); } update_tick(); notify_tick(); audio_tick(); { void mic_tick(void); mic_tick(); void share_tick(void); share_tick(); void rgb_tick(void); rgb_tick(); void load_tick(void); load_tick(); } trash_tick(); { void logs_tick(void); logs_tick(); void ssd_tick(void); ssd_tick(); } wall_tick(); { void clock_tick(void); clock_tick(); } { void drives_tick(void); drives_tick(); void home_tick(void); home_tick(); void swap_tick(void); swap_tick(); } pic_tick(); { void termpic_tick(void); termpic_tick(); } win_tick(); { void tiles_tick(void); tiles_tick(); } { void fold_tick(void); fold_tick(); void monitor_tick(void); monitor_tick(); }); STEP("Linux' disk and network", vm_poll(); { void gpu_tick(void); gpu_tick(); }); STEP("Linux' picture", linux_tick()); { int e = 0; STEP("programs in terminals", e = lx_terms()); if (e && term_waits()) { memset(&k, 0, sizeof k); return k; } } STEP("battery and temperature", { void smp_serve_more(void); smp_serve_more(); } thermal_tick()); STEP("USB", usbhid_tick(); { void devices_tick(void); devices_tick(); }); STEP("Bluetooth", bt_tick()); STEP("the test link", testlink_tick());                            /* lid, battery and temperature: acpi.c */
        lag_tick(); { int f = 0; u64 t0 = ticks_us(); due = 1000; if (!sys.safemode) { page_tick(); http_go(); if (http_active() || probe_active()) net_poll(), f = fib_run() + probe_active(); else fib_run(); due = fib_due(); } if (audio_busy() && due > 200) due = 200; loading = f > 0; slow_step("pages and Wi-Fi", t0); }      /* web pages on their way, and their scripts */
#endif
        if (try_key(&k)) { last_key_at = ticks_ms(); POINTER_TYPED(k); return k; }
#ifndef BOOTMGR
        if (!sys.safemode) { if (pointer_poll(&k)) { last_key_at = ticks_ms(); return k; } most = pointer_wait_ms(); if (smp_active() && most > 3) most = 3; if (loading || testlink_busy()) most = 1; { int tiles_moving(void); if (tiles_moving() && most > 3) most = 3; } if (due < most || due <= 20) { int d = due > 3 && due <= 20 ? 3 : due < 1 ? 1 : due; if (d < most) most = d; } }
#endif
        t = ticks_ms();
        if (ms >= 0 && t >= end) { memset(&k, 0, sizeof k); return k; }
        i = ms < 0 || end - t > (u64)most ? (u64)most : end - t;
#ifndef BOOTMGR
        if (web_awake() || lx_terms_on(2)) {      /* 2: also those that just wait. Whether they do is only looked at now and then, and who asks for a file then waited 3 ms */
            u64 a = rdtsc_(); web_rest(lxnet_busy() ? 1 : i > 4 ? 4 : (int)i); cpu_idle(rdtsc_() - a); continue; }      /* Linux may want something at any moment */
        if (!sys.safemode && !sys.installer && !tick_fine(most <= 3) && most <= 3) {    /* the firmware's clock is too coarse: wait here */
            u64 a = rdtsc_(); BS->Stall(i * 1000); cpu_idle(rdtsc_() - a); continue;
        }
#endif
        BS->SetTimer(timer, 2, i * 10000);
        { u64 a = rdtsc_(); BS->WaitForEvent(nev, ev, &i); cpu_idle(rdtsc_() - a); }
    }
}
