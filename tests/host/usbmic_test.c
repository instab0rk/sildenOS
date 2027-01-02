/* src/kernel/usbmic.c with microphones that are only pretended: what they say about themselves (USB Audio 1.0), what they are asked, and whether the sound comes out right.   tests/host/usbmic_test.sh */
#include "kernel.h"
#undef printf
int printf(const char *, ...); int vprintf(const char *, va_list);
static int bad; static u64 now_ = 100000; u64 ticks_ms(void) { return now_; } int thread_id(void) { return 0; } void klog(const char *f, ...) { va_list a; va_start(a, f); printf("   "); vprintf(f, a); va_end(a); } static EFI_BS bs_; EFI_BS *BS = &bs_;
#define MUST(x) do { if (!(x)) { if (bad++ < 15) printf("WRONG in line %d: %s\n", __LINE__, #x); } } while (0)
#include "../../src/kernel/usbmic.c"
Part part[PARTS]; int nparts, usb_born; static u8 *cfg; static int ncfg, set_ = -1, rate_, mute_ = 1; static Io u_; static EFI_STATUS gd(void *u, Desc *d) { d->iProd = 0; return 0; } void *proto(EFI_HANDLE h, EFI_GUID g) { return &u_; } EFI_HANDLE usbport_ctl(Part *p) { return (void *)7; }
int usb_ctl(Io *u, int type, int req, int val, int idx, void *d, int len) { u8 *b = d; if (type == 0x80 && req == 6) { memcpy(d, cfg, len < ncfg ? len : ncfg); return 1; } if (type == 1 && req == 11) { set_ = idx << 8 | val; return 1; } if (type == 0x22) { rate_ = b[0] | b[1] << 8 | b[2] << 16; return 1; } if (type == 0xA2) { b[0] = rate_; b[1] = rate_ >> 8; b[2] = rate_ >> 16; return 1; } if (type == 0x21) { mute_ = b[0]; return 1; } MUST(0); return 0; }
static void (*fn_)(const u8 *, int); static const char *no_; static int off_; const char *xhci_iso(EFI_HANDLE h, int port, int route, int addr, int max, int every, void (*fn)(const u8 *, int n)) { if (no_) return no_; fn_ = fn; return 0; } void xhci_iso_off(int gone) { off_++; fn_ = 0; } u32 xhci_iso_got(void) { return 1; }
/* a box with a socket and headphones, as most are: part 0 controls, 1 plays, 2 listens with 16 bits (setting 1) and 24 bits (2), part 3 has keys. Two channels */
static u8 boxy[] = { 9, 2, 0, 0, 4, 1, 0, 0x80, 50,  9, 4, 0, 0, 0, 1, 1, 0, 0,  10, 0x24, 1, 0, 1, 70, 0, 2, 1, 2,  12, 0x24, 2, 1, 1, 1, 0, 2, 3, 0, 0, 0,  10, 0x24, 6, 2, 1, 1, 1, 2, 2, 0,  9, 0x24, 3, 3, 1, 3, 0, 2, 0,  12, 0x24, 2, 4, 1, 2, 0, 1, 0, 0, 0, 0,  9, 0x24, 6, 5, 4, 1, 3, 0, 0,  9, 0x24, 3, 6, 1, 1, 0, 5, 0,
    9, 4, 1, 0, 0, 1, 2, 0, 0,  9, 4, 1, 1, 2, 1, 2, 0, 0,  7, 0x24, 1, 1, 1, 1, 0,  11, 0x24, 2, 1, 2, 2, 16, 1, 0x80, 0xBB, 0,  9, 5, 1, 5, 192, 0, 1, 0, 0x81,  7, 0x25, 1, 1, 0, 0, 0,  9, 5, 0x81, 0x11, 3, 0, 1, 2, 0,
    9, 4, 2, 0, 0, 1, 2, 0, 0,  9, 4, 2, 1, 1, 1, 2, 0, 0,  7, 0x24, 1, 6, 1, 1, 0,  14, 0x24, 2, 1, 2, 2, 16, 2, 0x44, 0xAC, 0, 0x80, 0xBB, 0,  9, 5, 0x82, 5, 196, 0, 1, 0, 0,  7, 0x25, 1, 1, 0, 0, 0,
    9, 4, 2, 2, 1, 1, 2, 0, 0,  7, 0x24, 1, 6, 1, 1, 0,  14, 0x24, 2, 1, 2, 3, 24, 2, 0x44, 0xAC, 0, 0x80, 0xBB, 0,  9, 5, 0x82, 5, 0x26, 1, 1, 0, 0,  7, 0x25, 1, 1, 0, 0, 0,  9, 4, 3, 0, 1, 3, 0, 0, 0,  9, 0x21, 0x11, 1, 0, 1, 0x22, 40, 0,  7, 5, 0x83, 3, 16, 0, 10 };
/* one voice, 24 bits, 96000 or 48000 as a range; and one that only knows 44100 */
static u8 studio[] = { 9, 2, 0, 0, 2, 1, 0, 0x80, 50,  9, 4, 0, 0, 0, 1, 1, 0, 0,  9, 0x24, 1, 0, 1, 30, 0, 1, 1,  12, 0x24, 2, 1, 1, 2, 0, 1, 0, 0, 0, 0,  9, 0x24, 3, 2, 1, 1, 0, 1, 0,  9, 4, 1, 0, 0, 1, 2, 0, 0,  9, 4, 1, 1, 1, 1, 2, 0, 0,  7, 0x24, 1, 2, 1, 1, 0,  14, 0x24, 2, 1, 1, 3, 24, 0, 0x80, 0xBB, 0, 0, 0x77, 1,  9, 5, 0x81, 0x0D, 0x26, 1, 1, 0, 0,  7, 0x25, 1, 1, 0, 0, 0 };
static u8 old[] = { 9, 2, 0, 0, 2, 1, 0, 0x80, 50,  9, 4, 0, 0, 0, 1, 1, 0, 0,  9, 4, 1, 1, 1, 1, 2, 0, 0,  7, 0x24, 1, 2, 1, 1, 0,  11, 0x24, 2, 1, 1, 2, 16, 1, 0x44, 0xAC, 0,  9, 5, 0x84, 1, 100, 0, 1, 0, 0,  7, 0x25, 1, 0, 0, 0, 0 };
static void plug(u8 *c, int n) { cfg = c; ncfg = n; c[2] = n; c[3] = n >> 8; memset(part, 0, sizeof part); nparts = 1; part[0].h = (void *)5; part[0].u = &u_; part[0].dev = usb_born + 1; part[0].vid = 0x1234; part[0].pid = 0xabcd; part[0].known = 1; part[0].cls = 1; part[0].sub = 2; part[0].port = 9; usb_born++; }
int main(void) {
    Way w; char id[40], name[60], say[120]; int what, i, k, n, r; i16 o[960]; u_.GetDev = (void *)gd;
    plug(boxy, sizeof boxy); MUST(usbmic_ways(boxy, sizeof boxy, &w)); MUST(w.ifn == 2 && w.alt == 1 && w.ep == 0x82 && w.ch == 2 && w.bytes == 2 && w.rate == 48000 && w.turn && w.fu == 5 && w.ac == 0);
    MUST(usbmic_ways(studio, sizeof studio, &w)); MUST(w.ifn == 1 && w.ep == 0x81 && w.ch == 1 && w.bytes == 3 && w.rate == 48000 && w.max == 294 && !w.fu); MUST(usbmic_ways(old, sizeof old, &w) && w.rate == 44100 && !w.turn && w.ep == 0x84);
    { static u8 play[sizeof boxy]; memcpy(play, boxy, sizeof boxy); for (i = 0; i < sizeof boxy; i += play[i]) if (play[i + 1] == 5 && play[i + 2] == 0x82) play[i + 2] = 2; MUST(!usbmic_ways(play, sizeof play, &w)); }      /* only a loudspeaker, with its way back for the pace */
    /* nonsense must not do harm: cut off anywhere, and changed at random */
    srand(3); for (i = 0; i <= (int)sizeof boxy; i++) { u8 *c = malloc(i + 1); memcpy(c, boxy, i); usbmic_ways(c, i, &w); free(c); } for (i = 0; i < 200000; i++) { static u8 c[sizeof boxy]; memcpy(c, boxy, sizeof c); for (k = 0; k < 6; k++) c[rand() % sizeof c] = rand(); if (usbmic_ways(c, sizeof c, &w)) MUST(w.ch >= 1 && w.ch <= 8 && w.bytes >= 2 && w.bytes <= 4 && w.max <= 1024 && w.rate >= 8000 && w.ep & 0x80); }
    /* opened, a tone in, the same tone out; closed */
    MUST(usbmic_way(0, id, name, &what) && !strcmp(id, "usb:1234:abcd") && what == 10 && !usbmic_way(1, id, name, &what)); usbmic_way(0, id, name, &what); MUST(usbmic_open(id, say) && set_ == 0x201 && rate_ == 48000 && !mute_ && usbmic_on());
    for (i = n = 0; i < 200; i++) { u8 b[192]; for (k = 0; k < 48; k++) { i16 v = (i16)((i * 48 + k) * 3); memcpy(b + k * 4, &v, 2); memcpy(b + k * 4 + 2, &v, 2); } fn_(b, 192); if (i % 7 == 6) while ((r = usbmic_read(o, 100)) > 0) for (k = 0; k < r; k++, n++) if (n > 1) MUST(o[k] == (i16)((n - 1) * 3)); } MUST(n > 9300);
    fn_(0, -1); MUST(!usbmic_on()); usbmic_close(); MUST(set_ == 0x200 && off_ == 1);
    plug(old, sizeof old); MUST(usbmic_way(0, id, name, &what) && usbmic_open(id, say)); for (i = n = 0; i < 1000; i++) { u8 b[200]; for (k = 0; k < 44; k++) { i16 v = 1000; memcpy(b + k * 2, &v, 2); } fn_(b, 88); while ((r = usbmic_read(o, 960)) > 0) { n += r; if (i > 5) MUST(o[r - 1] == 1000); } } printf("44000 numbers became %d\n", n); MUST(n > 47850 && n < 47950);
    for (i = 0; i < 2000; i++) { u8 b[88] = { 0 }; fn_(b, 88); } MUST(put_ - take_ <= HELD); usbmic_close();      /* nobody fetches it */
    no_ = "a reason"; MUST(!usbmic_open(id, say) && strstr(say, "a reason") && set_ == 0x100); no_ = 0; nparts = 0; MUST(!usbmic_open(id, say)); usb_born++; MUST(!usbmic_way(0, id, name, &what));
    printf(bad ? "%d WRONG\n" : "ALL PASSED\n", bad); return bad != 0;
}
