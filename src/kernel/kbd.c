/* Built-in (PS/2) keyboard, read directly.
   The firmware's PS/2 driver only knows a US keyboard: the extra key next to left Shift (< > on a Norwegian
   keyboard) never arrives through it. So we stop that driver and read the keyboard controller ourselves, with the
   real layout. Keyboards on USB: usbhid.c.
   Everything that touches the controller runs in one timer callback, every 10 ms, so nothing reads it twice. */
#include "kernel.h"

void outb_(int port, int v); int inb_(int port);
void key_break(void);
int kbd_layout_no(void), kbd_layout_mac(void);
/* the same for programs of lx.c, in the words of xkbcommon */
void kbd_keymap(char *o, int n) { snprintf(o, n, "xkb_keymap { xkb_keycodes { include \"evdev+aliases(qwerty)\" }; xkb_types { include \"complete\" }; xkb_compat { include \"complete\" }; xkb_symbols { include \"pc+%s+inet(evdev)\" }; };", kbd_layout_no() ? "no" : "us"); }      /* Apple's: kbd_keymap_all() in keymap.c */

/* scan code set 1: Norwegian (normal, Shift, AltGr) and US (normal, Shift). 0 = no character */
static const struct { u8 sc; u16 n, s, a, un, us; } tab[] = {
    {0x02,'1','!',0,'1','!'}, {0x03,'2','"','@','2','@'}, {0x04,'3','#',0xA3,'3','#'}, {0x05,'4',0xA4,'$','4','$'},
    {0x06,'5','%',0x20AC,'5','%'}, {0x07,'6','&',0,'6','^'}, {0x08,'7','/','{','7','&'}, {0x09,'8','(','[','8','*'},
    {0x0A,'9',')',']','9','('}, {0x0B,'0','=','}','0',')'}, {0x0C,'+','?',0,'-','_'}, {0x0D,'\\','`',0xB4,'=','+'},
    {0x10,'q','Q',0,'q','Q'}, {0x11,'w','W',0,'w','W'}, {0x12,'e','E',0x20AC,'e','E'}, {0x13,'r','R',0,'r','R'},
    {0x14,'t','T',0,'t','T'}, {0x15,'y','Y',0,'y','Y'}, {0x16,'u','U',0,'u','U'}, {0x17,'i','I',0,'i','I'},
    {0x18,'o','O',0,'o','O'}, {0x19,'p','P',0,'p','P'}, {0x1A,0xE5,0xC5,0,'[','{'}, {0x1B,0xA8,'^','~',']','}'},
    {0x1E,'a','A',0,'a','A'}, {0x1F,'s','S',0,'s','S'}, {0x20,'d','D',0,'d','D'}, {0x21,'f','F',0,'f','F'},
    {0x22,'g','G',0,'g','G'}, {0x23,'h','H',0,'h','H'}, {0x24,'j','J',0,'j','J'}, {0x25,'k','K',0,'k','K'},
    {0x26,'l','L',0,'l','L'}, {0x27,0xF8,0xD8,0,';',':'}, {0x28,0xE6,0xC6,0,'\'','"'}, {0x29,'|',0xA7,0,'`','~'},
    {0x2B,'\'','*',0,'\\','|'}, {0x2C,'z','Z',0,'z','Z'}, {0x2D,'x','X',0,'x','X'}, {0x2E,'c','C',0,'c','C'},
    {0x2F,'v','V',0,'v','V'}, {0x30,'b','B',0,'b','B'}, {0x31,'n','N',0,'n','N'}, {0x32,'m','M',0xB5,'m','M'},
    {0x33,',',';','<',',','<'}, {0x34,'.',':','>','.','>'}, {0x35,'-','_',0,'/','?'}, {0x39,' ',' ',' ',' ',' '},
    {0x56,'<','>','|','\\','|'},
    {0x37,'*','*',0,'*','*'}, {0x4A,'-','-',0,'-','-'}, {0x4E,'+','+',0,'+','+'},
};
/* Apple's Norwegian keyboard (from Unicode's CLDR, nb-t-k0-osx): normal, Shift, Option, Option and Shift. Both Option keys do that. Apple's keyboards send the numbers of the keys left of 1 and left of Z the other way round */
static const struct { u8 sc; u16 n, s, a, as; } mac[] = {
    {0x02,'1','!',0xA9,0xA1}, {0x03,'2','"',0x2122,0xAE}, {0x04,'3','#',0xA3,0xA5}, {0x05,'4','$',0x20AC,0xA2}, {0x06,'5','%',0x221E,0x2030}, {0x07,'6','&',0xA7,0xB6}, {0x08,'7','/','|','\\'}, {0x09,'8','(','[','{'}, {0x0A,'9',')',']','}'},
    {0x0B,'0','=',0x2248,0x2260}, {0x0C,'+','?',0xB1,0xBF}, {0x0D,0xB4,'`','`',0}, {0x12,'e','E',0xE9,0xC9}, {0x16,'u','U',0xFC,0xDC}, {0x19,'p','P',0x3C0,0x220F}, {0x1B,0xA8,'^','~',0}, {0x1F,'s','S',0xDF,0}, {0x27,0xF8,0xD8,0xF6,0xD6}, {0x28,0xE6,0xC6,0xE4,0xC4},
    {0x29,'<','>',0x2264,0x2265}, {0x2B,'@','*','\'',0}, {0x2E,'c','C',0xE7,0xC7}, {0x15,'y','Y',0xB5,0}, {0x34,'.',':',0x2026,0}, {0x35,'-','_',0x2013,0x2014}, {0x56,'\'',0xA7,0x20AC,0} };
/* keys without a character: scan code -> K_ value (the E0 versions are the same keys on the arrow block) */
static int special(int sc) {
    switch (sc) {
    case 0x01: return K_ESC; case 0x47: return K_HOME; case 0x48: return K_UP; case 0x49: return K_PGUP; case 0x4B: return K_LEFT;
    case 0x4D: return K_RIGHT; case 0x4F: return K_END; case 0x50: return K_DOWN; case 0x51: return K_PGDN; case 0x52: return K_INS; case 0x53: return K_DEL;
    case 0x57: return K_F11; case 0x58: return K_F12;
    }
    if (sc >= 0x3B && sc <= 0x44) return K_F1 + sc - 0x3B;
    return 0;
}

int linux_scan(int sc, int e0, int up); int linux_focus(void);
static EFI_HANDLE fw;                          /* the firmware driver's keyboard, to give it back */
static EFI_EVENT tick, ready;
static int on, fed; static char why[80] = "not started";
static Key q[64]; static volatile int qh, qt;
int kbd_caps; static int e0, e1, lsh, rsh, lct, rct, lal, ral, lwin, rwin, num = 1, led;
static u64 bytes;

static void kput(Key k) {
    int n = (qh + 1) & 63;
    if (n == qt) return;                       /* full: drop */
    q[qh] = k; qh = n;
    ((EFI_STATUS (*)(EFI_EVENT))BS->SignalEvent)(ready);
}
static void leds(void) { if (!(inb_(0x64) & 2)) { outb_(0x60, 0xED); led = 1; } }
int kbd_mute;                                                       /* devices.c: the built-in keyboard is switched off. Keys that are let go still count, so that none stays down */
static void scan(int b);
static void port_scan(int b) { if (kbd_mute && b < 0x80 && !e1) { e0 = 0; if (!led) return; } scan(b); }
static void scan(int b) {
    int up = b & 0x80, sc = b & 0x7f, x = e0, i, sh, c = 0, m, sm; Key k;
    bytes++;
    if (b == 0xFA) { if (led == 1 && !(inb_(0x64) & 2)) { outb_(0x60, (kbd_caps ? 4 : 0) | (num ? 2 : 0)); led = 2; } else led = 0; return; }
    if (b == 0xFE || b == 0xEE || b == 0x00 || b == 0xFF) return;   /* answers and errors */
    if (e1) { e1--; return; }                  /* Pause sends E1 1D 45 E1 9D C5: ignore */
    if (b == 0xE1) { e1 = 5; return; }
    if (b == 0xE0) { e0 = 1; return; }
    e0 = 0;
#ifndef BOOTMGR
    if ((x && sc == 0x37) || (!x && sc == 0x54)) { if (!up) { memset(&k, 0, sizeof k); k.key = K_PRINT; k.shift = lsh || rsh; kput(k); } return; }      /* Print Screen; 54 with Alt */
    if (x && (sc == 0x30 || sc == 0x2E || sc == 0x20)) { if (!up) { memset(&k, 0, sizeof k); k.key = sc == 0x30 ? K_VOLUP : sc == 0x2E ? K_VOLDOWN : K_MUTE; kput(k); } return; }      /* the keys for the volume */
    if (linux_scan(sc, x, up)) return;                      /* the LINUX tab: nearly every key goes there */
#endif
    if (x && (sc == 0x2A || sc == 0x36)) return;            /* fake Shift around the arrow block */
    switch (sc) {
    case 0x2A: lsh = !up; return; case 0x36: rsh = !up; return;
    case 0x1D: if (x) rct = !up; else lct = !up; return;
    case 0x38: if (x) ral = !up; else lal = !up;
#ifndef BOOTMGR
        { int switch_open(void); if (!x && up && switch_open()) { Key e; memset(&e, 0, sizeof e); e.ch = '\n'; kput(e); } }      /* Alt+Tab: letting go of Alt goes to the window that is chosen */
#endif
        return;
    case 0x5B: if (x) { lwin = !up; return; } break;
    case 0x5C: if (x) { rwin = !up; return; } break;
    case 0x3A: if (!up) { kbd_caps = !kbd_caps; leds(); } return;
    case 0x45: if (!up && !x) { num = !num; leds(); } return;
    case 0x46: return;
    }
    if (up) return;
    memset(&k, 0, sizeof k);
    k.shift = lsh || rsh; k.ctrl = lct || rct; k.alt = lal; k.logo = lwin || rwin;
    if (sc == 0x1C) { k.ch = '\n'; kput(k); return; }
    if (sc == 0x0E) { k.ch = 8; kput(k); return; }
    if (sc == 0x0F) { k.ch = 9; kput(k); return; }
    if (x && sc == 0x35) { k.ch = '/'; kput(k); return; }
    if (!x && sc >= 0x47 && sc <= 0x53 && sc != 0x4A && sc != 0x4E && num) {        /* number pad with Num Lock */
        static const char d[] = "789-456+1230"; k.ch = sc == 0x53 ? (kbd_layout_no() ? ',' : '.') : d[sc - 0x47]; kput(k); return;
    }
    if ((k.key = special(sc))) { kput(k); return; }
    if (x) return;                             /* media and other laptop keys */
    for (i = 0; i < (int)(sizeof tab / sizeof *tab); i++) if (tab[i].sc == sc) break;
    if (i == (int)(sizeof tab / sizeof *tab)) return;
    sh = k.shift;
    for (sm = 0, m = -1; kbd_layout_mac() && sm < (int)(sizeof mac / sizeof *mac); sm++) if (mac[sm].sc == sc) m = sm;
    if (m >= 0) {
        int letter = (mac[m].n >= 'a' && mac[m].n <= 'z') || mac[m].n == 0xF8 || mac[m].n == 0xE6; if (letter && kbd_caps) sh = !sh;
        c = sh ? mac[m].s : mac[m].n; if ((ral || lal) && (sh ? mac[m].as : mac[m].a)) c = sh ? mac[m].as : mac[m].a, k.ctrl = k.alt = 0;
    } else if (kbd_layout_no()) {
        int letter = (tab[i].n >= 'a' && tab[i].n <= 'z') || tab[i].n == 0xE5 || tab[i].n == 0xF8 || tab[i].n == 0xE6;
        if (letter && kbd_caps) sh = !sh;
        if (ral || (k.ctrl && k.alt)) { if (tab[i].a) { c = tab[i].a; k.ctrl = k.alt = 0; } else c = tab[i].n; }
        else c = sh ? tab[i].s : tab[i].n;
    } else {
        if (kbd_caps && tab[i].un >= 'a' && tab[i].un <= 'z') sh = !sh;
        c = sh ? tab[i].us : tab[i].un;
    }
    if (!c) return;
    if (k.ctrl) {                              /* Ctrl+letter: the letter, lower case */
        if (c >= 'A' && c <= 'Z') c += 32;
        if (c == 'c' && !k.alt) key_break();
    }
    k.ch = c; kput(k);
}
/* a character that came from the firmware's keyboard driver: which key was that? 0: none. *mod: 1 Shift, 2 AltGr, 3 both */
int kbd_find(int ch, int *mod) {
    int i, j, no = kbd_layout_no(), mc = kbd_layout_mac(); *mod = 0; if (ch == '\n') return 0x1C; if (ch == 8) return 0x0E; if (ch == 9) return 0x0F;
    for (i = 0; mc && ch && i < (int)(sizeof mac / sizeof *mac); i++) for (j = 0; j < 4; j++) if ((j == 0 ? mac[i].n : j == 1 ? mac[i].s : j == 2 ? mac[i].a : mac[i].as) == ch) { *mod = j; return mac[i].sc; }
    for (i = 0; i < (int)(sizeof tab / sizeof *tab); i++) { if ((no ? tab[i].n : tab[i].un) == ch) return tab[i].sc; if ((no ? tab[i].s : tab[i].us) == ch) { *mod = 1; return tab[i].sc; } if (no && tab[i].a == ch) { *mod = 2; return tab[i].sc; } } return 0;
}
int kbd_ctrl(void) { return lct || rct; } int kbd_logo(void) { return lwin || rwin; }
int kbd_held(int c) { return c == 29 ? lct : c == 97 ? rct : c == 42 ? lsh : c == 54 ? rsh : c == 56 ? lal : c == 100 ? ral : 0; }      /* by Linux' numbers */
/* ---- a PS/2 mouse or touchpad on the controller's second port ---- */
void mouse_input(int dx, int dy, int wheel, int b);
static int aux_on, aux_id, aux_n, aux_stale, aux_packets; static u8 aux_p[4]; static char aux_why[80] = "not started (needs: keyboard own)"; static EFI_HANDLE fw_mouse;
int syn_start(void); void syn_end(void); int syn_on(void); int syn_byte(int b); void syn_fresh(void); void syn_late(void); static int aux_mid, aux_again; static volatile u32 aux_at;      /* aux_mid: in the middle of a packet; aux_at: when the last byte came */
static void aux_byte(int b) {
    int dx, dy, w = 0;
    aux_stale = 0; aux_at = (u32)ticks_ms(); aux_mid = 1;
    if (!aux_on) return;
    if (syn_on()) { static int n; if (!(++n % 6)) aux_packets++; if (syn_byte(b)) aux_again = 1; return; }
    if (!aux_n && !(b & 8)) return;                              /* out of step: the first byte always has bit 3 set */
    aux_p[aux_n++] = b;
    if (aux_n < (aux_id == 3 ? 4 : 3)) return;
    aux_n = 0;
    if (aux_p[0] & 0xC0) return;                                 /* moved too fast to count */
    dx = aux_p[1] - (aux_p[0] << 4 & 0x100); dy = aux_p[2] - (aux_p[0] << 3 & 0x100);
    if (aux_id == 3) w = (signed char)aux_p[3];
    aux_packets++;
    mouse_input(dx, -dy, -w, aux_p[0] & 7);                     /* PS/2 counts up and wheel-down as positive */
}
/* The controller holds a single byte, and the next one comes a thousandth of a second after that was fetched. Our timer looks every 10 ms, and a touchpad sends 480 bytes
 * a second: with one byte for every look it is late, and keys wait behind it. So while something moves another thread of the processor fetches them (pump), and until that one
 * is there the timer waits a moment for the rest of a packet. port_: who is at the controller */
static volatile int port_, pumping, pump_end; static volatile u16 pq[512]; static volatile u32 pqh, pqt; int xchg_(volatile int *p, int v); void pause_(void); u64 rdtsc_(void); u64 tsc_ms(void);
static void port_take(void) { while (xchg_(&port_, 1)) pause_(); }
static int pump(void *arg) {
    u64 ms = tsc_ms(), last = rdtsc_(); pumping = 1;
    while (!pump_end && rdtsc_() - last < ms * 300) { int s, i; port_take(); if (pqh - pqt < 500) { s = inb_(0x64); if (s != 0xFF && s & 1) { pq[pqh & 511] = inb_(0x60) | (s & 0x20) << 3; pqh++; if (s & 0x20) last = rdtsc_(); } } port_ = 0; for (i = 0; i < 300; i++) pause_(); }
    pumping = 0; return 1;
}
static void kpoll(EFI_EVENT e, void *ctx) {
    int i, s, aux = 0; u64 t0 = rdtsc_(), ms = tsc_ms(); port_take();
    while (pqt != pqh) { s = pq[pqt & 511]; pqt++; if (s & 0x100) aux_byte(s & 255), aux = 1; else port_scan(s & 255); }
    for (i = 0; i < 32; i++) {
        s = inb_(0x64);
        if (s != 0xFF && !(s & 1) && aux && !pumping && ((syn_on() ? aux_mid : aux_n) != 0) && rdtsc_() - t0 < ms * 6) { u64 t = rdtsc_(); while (!((s = inb_(0x64)) & 1) && rdtsc_() - t < ms * 3 / 2) pause_(); }
        if (s == 0xFF || !(s & 1)) break;
        if (s & 0x20) { aux_byte(inb_(0x60)); aux = 1; continue; }   /* from the mouse or touchpad */
        port_scan(inb_(0x60));
    }
    port_ = 0; if (!aux && (aux_n || aux_mid) && ++aux_stale > 5) aux_n = aux_mid = 0, syn_late();            /* half a packet, then nothing: start again */
}

int kbd_get(Key *k) {
    u64 t; int r = 0;
    if (!on && !fed) return 0;
    t = BS->RaiseTPL(16);
    if (qt != qh) { *k = q[qt]; qt = (qt + 1) & 63; r = 1; }
    BS->RestoreTPL(t);
    return r;
}
int kbd_waits(void) { return qt != qh; }      /* keys that nobody has fetched yet */
EFI_EVENT kbd_event(void) { return on || fed ? ready : 0; }
/* keys from USB (usbhid.c), as the scan codes of the built-in keyboard. 1: they may come */
int kbd_ready(void) { if (!ready && EFI_ERR(BS->CreateEvent(0, 0, 0, 0, &ready))) { ready = 0; return 0; } fed = 1; return 1; }
void kbd_feed(int b) { scan(b); }

/* controller helpers, used only while our timer is not running */
static int wait_in(void) { int i; for (i = 0; i < 100000; i++) if (!(inb_(0x64) & 2)) return 1; return 0; }
/* a byte from the keyboard side (aux 0) or the mouse side (aux 1); bytes from the other side are dropped, so a
 * mouse or touchpad that is moved meanwhile cannot be mistaken for an answer */
static int hasty;                                                /* nobody answered at the last start: do not wait a second again */
static int read_from(int aux, int *v) { int i, s; for (i = aux ? 100000 : hasty ? 30000 : 300000; i > 0; i--) { s = inb_(0x64); if (s & 1) { int b = inb_(0x60); if (((s & 0x20) != 0) == aux) { *v = b; return 1; } } } return 0; }
static int read_out(int *v) { return read_from(0, v); }
static int dev_cmd(int c, int want) {            /* a command to the keyboard; returns 1 when it answers 'want' */
    int v, tries;
    if (!wait_in()) return 0;
    outb_(0x60, c);
    for (tries = 0; tries < 4; tries++) { if (!read_out(&v)) return 0; if (v == want) return 1; }
    return 0;
}
static void drain(void) { int i; for (i = 0; i < 64 && (inb_(0x64) & 1); i++) { inb_(0x60); BS->Stall(100); } }
static int ctl_read(int cmd, int *v) { if (!wait_in()) return 0; outb_(0x64, cmd); return read_out(v); }
static void ctl_write_cfg(int cfg) { if (wait_in()) { outb_(0x64, 0x60); if (wait_in()) outb_(0x60, cfg); } }
static int read_aux(int *v) { return read_from(1, v); }
static int aux_cmd(int c) {                                      /* a command to the mouse; 1 when it says yes (FA) */
    int v, i;
    if (!wait_in()) return 0; outb_(0x64, 0xD4);
    if (!wait_in()) return 0; outb_(0x60, c);
    for (i = 0; i < 3; i++) { if (!read_aux(&v)) return 0; if (v == 0xFA) return 1; if (v == 0xFE || v == 0xFC) return 0; }
    return 0;
}
static int is_pnp(EFI_HANDLE h, int cls) {                      /* PNP03xx keyboards, PNP0Fxx mice */
    EFI_DP *d = proto(h, (EFI_GUID)G_DP);
    for (; d && d->Type != 0x7f; d = (EFI_DP *)((u8 *)d + d->Len)) {
        if (d->Len < 4) break;
        if (d->Type == 2 && d->SubType == 1) { u32 hid = *(u32 *)((u8 *)d + 4); if ((hid & 0xffff) == 0x41d0 && ((hid >> 16) & 0xff00) == cls) return 1; }
    }
    return 0;
}
/* with the controller to ourselves (TPL 31, timer not running) */
static void aux_off(int cfg0, const char *why) {                  /* back to how the firmware left it, second port off */
    if (wait_in()) outb_(0x64, 0xA7);
    if (cfg0 >= 0) ctl_write_cfg(cfg0 | 0x20);
    drain(); snprintf(aux_why, sizeof aux_why, "%s", why);
}
/* who is it? Synaptics and Elan touchpads and TrackPoints pretend to be a simple mouse until they are asked in their own way */
static char aux_who[90];
int aux_send(int c) { return aux_cmd(c); } int aux_answer(int *v) { return read_aux(v); }      /* for synaptics.c */
static int aux_ask(int c, int *a, int n) { int i; if (!aux_cmd(c)) return 0; for (i = 0; i < n; i++) if (!read_aux(&a[i])) return 0; return 1; }
static int syn_ask(int q, int *a) { int i; for (i = 6; i >= 0; i -= 2) if (!aux_cmd(0xE8) || !aux_cmd(q >> i & 3)) return 0; return aux_ask(0xE9, a, 3); }
static void aux_name(void) {
    int a[3], c[3]; strcpy(aux_who, "an ordinary mouse, or something that does not say more");
    if (syn_ask(0, a) && a[1] == 0x47) { snprintf(aux_who, sizeof aux_who, "Synaptics touchpad %d.%d", a[2] & 15, a[0]); if (syn_ask(2, c)) snprintf(aux_who + strlen(aux_who), 40, ", abilities %02x%02x%02x", c[0], c[1], c[2]); if (syn_ask(0x0C, c)) snprintf(aux_who + strlen(aux_who), 20, " %02x%02x%02x", c[0], c[1], c[2]); }
    else if (aux_cmd(0xF6) && aux_cmd(0xE6) && aux_cmd(0xE6) && aux_cmd(0xE6) && aux_ask(0xE9, a, 3) && a[0] == 0x3C && a[1] == 3) snprintf(aux_who, sizeof aux_who, "Elan touchpad (%02x)", a[2]);
    else if (aux_ask(0xE1, a, 2) && a[0] >= 1 && a[0] <= 4) snprintf(aux_who, sizeof aux_who, "TrackPoint, maker %d, version %02x", a[0], a[1]);
    drain();
}
const char *kbd_aux_name(void) { return aux_who; }
static void aux_start(void) {
    int v = -1, cfg0 = -1, cfg;
    aux_on = aux_n = aux_id = 0;
    drain();
    if (!ctl_read(0x20, &cfg0)) { strcpy(aux_why, "the keyboard controller did not say how it is set up"); return; }
    if (wait_in()) outb_(0x64, 0xA8);                            /* second port on */
    if (!ctl_read(0xA9, &v) || v != 0) { snprintf(aux_why, sizeof aux_why, "no second PS/2 port (test %d)", v); aux_off(cfg0, aux_why); return; }
    cfg = cfg0 & ~0x22;                                          /* its clock on, no interrupts; everything else as it was */
    if (cfg != cfg0) ctl_write_cfg(cfg);
    if (!aux_cmd(0xF6)) { aux_off(cfg0, "no PS/2 mouse or touchpad"); return; }
    aux_name(); aux_cmd(0xF6);
    syn_fresh(); if (syn_start()) ; else { aux_cmd(0xF6); if (aux_cmd(0xF3) && aux_cmd(200) && aux_cmd(0xF3) && aux_cmd(100) && aux_cmd(0xF3) && aux_cmd(80) && aux_cmd(0xF2) && read_aux(&v)) aux_id = v;   /* the wheel "knock" */
    if (aux_cmd(0xF3)) aux_cmd(100); }
    if (!aux_cmd(0xF4)) { aux_off(cfg0, "the mouse did not start"); return; }
    /* the keyboard must still answer, and still be set up as before */
    if (!dev_cmd(0xEE, 0xEE) || !ctl_read(0x20, &v) || (v & 0x51) != (cfg0 & 0x51)) { syn_end(); aux_cmd(0xF5); aux_off(cfg0, "switched off again: the keyboard did not answer properly with it on"); dev_cmd(0xF4, 0xFA); return; }
    aux_on = 1; snprintf(aux_why, sizeof aux_why, "own driver, %s", syn_on() ? "a touchpad with all its fingers" : aux_id == 3 ? "with wheel" : "no wheel");
}
int smp_threads(void);
/* from the main program, all the time (pointer.c): the other thread, and a touchpad that has to be told everything again */
void aux_tick(void) {
    static int job = -1, again; if (job >= 0) { if (!task_done(job)) goto lost; task_join(job); job = -1; } if (on && aux_on && !pump_end && (u32)ticks_ms() - aux_at < 100 && smp_threads() > 1) job = spawn(pump, 0);
lost: if (aux_again) { aux_again = 0; if (on && aux_on && again < 5) { u64 t = BS->RaiseTPL(31); again++; port_take(); aux_start(); pqt = pqh; port_ = 0; BS->RestoreTPL(t); klog("keyboard: the touchpad was started again: %s\n", aux_why); } }
}
const char *kbd_mouse_status(void) { static char b[120]; if (!aux_on) return aux_why; snprintf(b, sizeof b, "%s, %d packets", aux_why, aux_packets); return b; }
static int is_ps2_keyboard(EFI_HANDLE h) { return is_pnp(h, 0x0300); }
static void give_back(void) { if (fw) BS->ConnectController(fw, 0, 0, 1); fw = 0; if (fw_mouse) BS->ConnectController(fw_mouse, 0, 0, 1); fw_mouse = 0; }
static void take_mouse(void) {                                   /* the firmware's PS/2 mouse driver reads the same port: stop it */
    EFI_GUID g = {0x31878c87,0x0b75,0x11d5,{0x9a,0x4f,0x00,0x90,0x27,0x3f,0xc1,0x4d}}; EFI_HANDLE *h; u64 n, i;
    fw_mouse = 0;
    if (EFI_ERR(BS->LocateHandleBuffer(2, &g, 0, &n, &h))) return;
    for (i = 0; i < n && !fw_mouse; i++) if (is_pnp(h[i], 0x0f00)) fw_mouse = h[i];
    BS->FreePool(h);
    if (fw_mouse && EFI_ERR(BS->DisconnectController(fw_mouse, 0, 0))) fw_mouse = 0;
}
static int start(void) {
    EFI_GUID g = G_CONINEX; EFI_HANDLE *h; u64 n, i; int v, cfg;
    if (on) return 1;
    if (inb_(0x64) == 0xFF) { strcpy(why, "this PC has no PS/2 keyboard controller"); return 0; }
    fw = 0;
    if (!EFI_ERR(BS->LocateHandleBuffer(2, &g, 0, &n, &h))) { for (i = 0; i < n && !fw; i++) if (is_ps2_keyboard(h[i])) fw = h[i]; BS->FreePool(h); }
    if (!fw) { strcpy(why, "the firmware shows no PS/2 keyboard"); return 0; }
    if (EFI_ERR(BS->DisconnectController(fw, 0, 0))) { fw = 0; strcpy(why, "the firmware would not let go of the keyboard"); return 0; }
    { u64 t = BS->RaiseTPL(31);                                  /* nothing else may touch the controller now */
      for (i = 0; i < 32 && (inb_(0x64) & 1); i++) inb_(0x60);
      cfg = -1;
      if (wait_in()) { outb_(0x64, 0x20); if (read_out(&v)) cfg = v; }
      if (cfg >= 0 && ((cfg & 0x50) != 0x40)) { cfg = (cfg | 0x40) & ~0x10; if (wait_in()) { outb_(0x64, 0x60); if (wait_in()) outb_(0x60, cfg); } }   /* translated scan codes, keyboard clock on */
      if (wait_in()) outb_(0x64, 0xAE);                         /* keyboard interface on */
      v = dev_cmd(0xEE, 0xEE);                                    /* echo: is it there? */
      if (v) { dev_cmd(0xF4, 0xFA); if (dev_cmd(0xF3, 0xFA)) dev_cmd(0x00, 0xFA); }   /* scanning on, fast repeat */
      BS->RestoreTPL(t);
    }
    if (v && sys.installer) strcpy(aux_why, "off when started from a USB stick (installer mode)");
    else if (v) { u64 t; take_mouse(); t = BS->RaiseTPL(31); aux_start(); BS->RestoreTPL(t); klog("keyboard: PS/2 mouse: %s; %s\n", aux_why, aux_who); }
    if (!v) { give_back(); strcpy(why, "the keyboard did not answer; using the firmware's driver"); return 0; }
    qh = qt = 0; if (!ready && EFI_ERR(BS->CreateEvent(0, 0, 0, 0, &ready))) ready = 0; e0 = e1 = lsh = rsh = lct = rct = lal = ral = lwin = rwin = 0;
    if (!ready || EFI_ERR(BS->CreateEvent(0x80000200, 16, kpoll, 0, &tick))) { give_back(); strcpy(why, "no timer"); return 0; }
    BS->SetTimer(tick, 1, 100000);                               /* every 10 ms */
    on = 1; strcpy(why, "own driver");
    return 1;
}
static void stop(void) {
    if (!on) return;
    BS->SetTimer(tick, 0, 0); BS->CloseEvent(tick); on = 0; { int i; pump_end = 1; for (i = 0; i < 100 && pumping; i++) BS->Stall(1000); pump_end = 0; pqt = pqh; }
    if (aux_on) { u64 t = BS->RaiseTPL(31); syn_end(); aux_cmd(0xF5); BS->RestoreTPL(t); aux_on = 0; strcpy(aux_why, "not started (needs: keyboard own)"); }
    give_back(); strcpy(why, "firmware driver (keyboard firmware)");
}
void kbd_init(void) {
    char *t = sys.safemode ? 0 : read_file("/system/keyboard.cfg", 0), v[16] = "own";
    if (t) { char a[8] = ""; cfg_get(t, "keyboard", v, 16); cfg_get(t, "answer", a, 8); hasty = !strcmp(a, "no"); free(t); }
    if (sys.installer) { strcpy(why, "firmware driver (installer)"); strcpy(aux_why, "off when started from a USB stick (installer mode)"); return; }
    if (sys.safemode) { strcpy(why, "firmware driver (safe mode)"); return; }
    if (!strcmp(v, "trying")) { if (!sys.readonly) write_note("/system/keyboard.cfg", "keyboard=firmware\n"); strcpy(why, "firmware driver (the last start stopped while switching)"); return; }
    if (strcmp(v, "own")) { strcpy(why, "firmware driver (keyboard firmware)"); return; }
    void kbd_fast_repeat(void); kbd_fast_repeat();
    if (!sys.readonly) write_note("/system/keyboard.cfg", "keyboard=trying\n");
    { u64 t0 = ticks_ms(); int silent = !start() && strstr(why, "did not answer"); hasty = 0; if (!sys.readonly) write_note("/system/keyboard.cfg", silent ? "keyboard=own\nanswer=no\n" : "keyboard=own\n"); klog("keyboard: %s (%d ms)\n", why, (int)(ticks_ms() - t0)); }
}
int kbd_own(void) { return on; } const char *kbd_why(void) { return why; }
int usbhid_own(int own), hid_keys(void), usbhid_fast(int on); void usbhid_show(void), usbhid_again(void), usbhid_tick(void);
int c_keyboard(int c, char **v) {
    if (c > 2 && !strcmp(v[1], "usb") && (!strcmp(v[2], "own") || !strcmp(v[2], "firmware"))) { usbhid_own(v[2][0] == 'o'); if (!write_file("/system/usb.cfg", v[2], strlen(v[2]))) printf(T_GW "Not saved (read-only disc)." T_TEXT "\n"); return 0; }
    if (c > 2 && !strcmp(v[1], "usb") && !strcmp(v[2], "fast")) { int n = usbhid_fast(c < 4 ? -1 : !strcmp(v[3], "on")); if (!n) printf("The firmware fetches keys and movements (" T_HI "keyboard usb fast on" T_TEXT ": sildenOS itself).\n"); else if (c > 3) printf("Type something and move the mouse: each goes over while it is used, and back by itself when it is not heard.\n"); else printf("sildenOS fetches keys and movements itself: %d pipes now.\n", n - 1); return 0; }
    if (c > 2 && !strcmp(v[1], "usb") && !strcmp(v[2], "again")) { u64 t = ticks_ms(); int i = usbhid_own(-1); if (!i) { printf("The firmware reads the keyboards on USB now: " T_HI "keyboard usb own" T_TEXT "\n"); return 1; } set_status(C_GW, "Looking for keyboards again ..."); printf("Looking for keyboards again ...\n"); redraw(); usbhid_again(); while (ticks_ms() - t < 6000) { usbhid_tick(); sleep_ms(50); } i = hid_keys(); usbhid_show(); set_status(i ? C_OK : C_GW, i ? "Keyboards: %d. Try to type" : "No keyboard answers. Put it in once more, at another port", i); return !i; }
    if (c > 1) {
        if (strcmp(v[1], "own") && strcmp(v[1], "firmware")) { printf("usage: keyboard [own | firmware]        the laptop's own\n       keyboard usb own | firmware     keyboards and mice on USB\n       keyboard usb fast on | off      fetched by sildenOS itself, not by the firmware: nothing gets lost while a game runs\n       keyboard usb again              looks for them again, when a new one stays dead\n"); return 1; }
        if (v[1][0] == 'o') { if (!start()) { printf(T_BAD "%s" T_TEXT "\n", why); return 1; } } else stop();
        if (!write_file("/system/keyboard.cfg", v[1][0] == 'o' ? "keyboard=own\n" : "keyboard=firmware\n", v[1][0] == 'o' ? 13 : 18)) printf(T_GW "Not saved (read-only disc)." T_TEXT "\n");
    }
    printf("built-in keyboard  " T_HI "%s" T_TEXT "\n", why);
    printf("layout             " T_HI "%s" T_TEXT "   (keymap no | no-mac | us)\n", sys.keymap);
    if (on || fed) printf("bytes read         %d\n", (int)bytes); { char b[300]; void linux_keys(char *, int); linux_keys(b, sizeof b); printf("keys for Firefox   %s\n" T_SUB "                   how many ms it was down, + until Linux took it, + until the next picture" T_TEXT "\n", b); } usbhid_show();
    printf(T_SUB "own: sildenOS reads the PS/2 keyboard itself, so every key of the layout works (also < > |).\n"
           "firmware: the PC's own driver, US keys only. For USB: keyboard usb own | firmware." T_TEXT "\n");
    return 0;
}
