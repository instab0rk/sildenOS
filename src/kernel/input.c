/* Keyboard. UEFI only knows the US layout, so other layouts are mapped back from the US character. */
#include "kernel.h"
static EFI_CONINEX *ex; static EFI_EVENT timer;

/* pairs: US character, wanted character */
static const char no_map[] = "`|~§@\"$¤^&&/*(())=-+_?=\\+`[å{Å]¨}^;ø:Ø'æ\"Æ\\'|*<;>:/-?_";
static const char no_altgr[] = "2@3£4$7{8[9]0}=´]~e€,<.>\\<";
static const struct { const char *name, *map, *altgr; } maps[] = {{ "us", "", "" }, { "no", no_map, no_altgr }};
static int map;
int utf8_next(const char **s);

int set_keymap(const char *n) { int i; for (i = 0; i < 2; i++) if (!stricmp(n, maps[i].name)) { map = i; strcpy(sys.keymap, maps[i].name); return 1; } return 0; }
static int look(const char *m, int c) { while (*m) { int a = utf8_next(&m), b = utf8_next(&m); if (a == c) return b; } return 0; }

int key_own;                                                    /* the last key came from the built-in keyboard, whose keys Linux gets directly (kbd.c) */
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
int kbd_layout_no(void) { return map == 1; }
#ifndef BOOTMGR
int kbd_get(Key *k); EFI_EVENT kbd_event(void);
#else
static int kbd_get(Key *k) { return 0; } static EFI_EVENT kbd_event(void) { return 0; }
#endif
static int try_key(Key *k) {
    EFI_KEYEX e; int c, r;
    memset(k, 0, sizeof *k); memset(&e, 0, sizeof e);
    if (kbd_get(k)) { key_own = 1; return 1; } key_own = 0;                                  /* the built-in keyboard, read by kbd.c */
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
int cursor_shown(void) { u64 t = ticks_ms(), d = t - last_key_at; return d < 600 || ((d - 600) / 500 & 1) == 0; }
#ifndef BOOTMGR
void page_tick(void); int probe_active(void); void http_go(void); int http_active(void); int fib_run(void); void net_poll(void); static int loading, due;
#endif
#ifndef BOOTMGR
void lock_tick(void); void log_tick(void); void vm_poll(void); int vm_running(void); int vm_frozen(void); void vm_rest(int ms); void linux_tick(void);
#endif
#ifndef BOOTMGR
/* into the log (the command log): what kept the main core from keys and the screen */
static struct { const char *what; u32 now, was; } steps[12]; static u64 steps_at;
void slow_step(const char *what, u64 since) { static int n; u64 t = ticks_ms(); int i; if (t - steps_at > 30000) { for (i = 0; i < 12; i++) steps[i].was = steps[i].now, steps[i].now = 0; steps_at = t; } if (t - since >= 3) for (i = 0; i < 12; i++) { if (!steps[i].what) steps[i].what = what; if (steps[i].what == what) { if (t - since > steps[i].now) steps[i].now = (u32)(t - since); break; } }
    if (t - since >= 100 && n < 60) { n++; klog("slow: %s took %d ms\n", what, (int)(t - since)); } }
void steps_line(char *o, int n) { int i, l = 0; snprintf(o, n, "nothing took long"); for (i = 0; i < 12 && steps[i].what && l < n - 60; i++) { u32 k = steps[i].now > steps[i].was ? steps[i].now : steps[i].was; if (k) l += snprintf(o + l, n - l, "%s%s %u ms", l ? ", " : "", steps[i].what, k); } }      /* the longest of each in the last half minute or two */
void usbhid_tick(void);
#define STEP(what, x) { u64 t0_ = ticks_ms(); x; slow_step(what, t0_); }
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
        STEP("the log", lock_tick(); log_tick(); update_tick(); notify_tick(); audio_tick(); cal_tick(); trash_tick(); wall_tick()); STEP("Linux' disk and network", vm_poll()); STEP("Linux' picture", linux_tick()); STEP("battery and temperature", smp_serve(); thermal_tick()); STEP("USB", usbhid_tick());                            /* lid, battery and temperature: acpi.c */
        { int f = 0; u64 t0 = ticks_ms(); due = 1000; if (!sys.safemode) { page_tick(); http_go(); if (http_active() || probe_active()) net_poll(), f = fib_run() + probe_active(); else fib_run(); due = fib_due(); } if (audio_busy() && due > 200) due = 200; loading = f > 0; slow_step("pages and Wi-Fi", t0); }      /* web pages on their way, and their scripts */
#endif
        if (try_key(&k)) { last_key_at = ticks_ms(); POINTER_TYPED(k); return k; }
#ifndef BOOTMGR
        if (!sys.safemode) { if (pointer_poll(&k)) { last_key_at = ticks_ms(); return k; } most = pointer_wait_ms(); if (smp_active() && most > 3) most = 3; if (loading) most = 1; if (due < most || due <= 20) { int d = due > 3 && due <= 20 ? 3 : due < 1 ? 1 : due; if (d < most) most = d; } }
#endif
        t = ticks_ms();
        if (ms >= 0 && t >= end) { memset(&k, 0, sizeof k); return k; }
        i = ms < 0 || end - t > (u64)most ? (u64)most : end - t;
#ifndef BOOTMGR
        if (vm_running() && !vm_frozen()) { u64 a = rdtsc_(); vm_rest(i > 4 ? 4 : (int)i); cpu_idle(rdtsc_() - a); continue; }      /* Linux may want something at any moment */
        if (!sys.safemode && !sys.installer && !tick_fine(most <= 3) && most <= 3) {    /* the firmware's clock is too coarse: wait here */
            u64 a = rdtsc_(); BS->Stall(i * 1000); cpu_idle(rdtsc_() - a); continue;
        }
#endif
        BS->SetTimer(timer, 2, i * 10000);
        { u64 a = rdtsc_(); BS->WaitForEvent(nev, ev, &i); cpu_idle(rdtsc_() - a); }
    }
}
