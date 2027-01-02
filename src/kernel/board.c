/* A desktop PC: what kind of PC it is, the chip on the board that watches fans and temperatures, and what an NVIDIA graphics card says about itself.
 *
 * The board: ITE's IT8689E and its relatives, on Gigabyte boards. It is a "Super I/O" chip: two ports lead to its settings, which say where its readings are. How: Linux, drivers/hwmon/it87.c.
 * The chip runs the fans by itself, by the curves of the firmware setup, and that stays so. sildenOS reads, and does one thing more when the processor gets hot in spite of all, or "fan max" is
 * chosen: every fan at full speed. What was set before is put back afterwards. It never slows a fan down. Only looked for in PCs that call themselves desktops, on boards of this maker.
 *
 * The graphics card: only read. Its firmware looks after its own fans. Places: Linux, nouveau (gp100.c, gv100.c). A card that does not know them answers with nonsense, which is told apart.
 * Test, with a chip made of paper: tests/host/board_test.c */
#ifndef BOARD_TEST
#include "kernel.h"
#include <lai/host.h>
void outb_(int port, int v); int inb_(int port);
/* the tables of the firmware about the PC (SMBIOS): the first entry of a kind */
static u8 *smb(int kind, u8 **end) {
    static const EFI_GUID g3 = {0xF2FD1544,0x9794,0x4A2C,{0x99,0x2E,0xE5,0xBB,0xCF,0x20,0xE3,0x94}}, g2 = {0xEB9D2D31,0x2D88,0x11D3,{0x9A,0x16,0x00,0x90,0x27,0x3F,0xC1,0x4D}};
    struct { EFI_GUID g; u8 *p; } *t = (void *)ST->Tables; u64 i; u8 *s = 0, *e; u32 len = 0;
    for (i = 0; i < ST->nTables; i++) if (!memcmp(&t[i].g, &g3, 16)) s = (u8 *)*(u64 *)(t[i].p + 16), len = *(u32 *)(t[i].p + 12); else if (!s && !memcmp(&t[i].g, &g2, 16)) s = (u8 *)(u64)*(u32 *)(t[i].p + 24), len = *(u16 *)(t[i].p + 22);
    if (!s) return 0; for (e = s + len; s + 4 < e && s[0] != 127; ) { if (s[0] == kind && s[1] >= 6) { *end = e; return s; } if (s[1] < 4) return 0; s += s[1]; while (s + 1 < e && (s[0] || s[1])) s++; s += 2; } return 0;
}
/* 1 a laptop, 2 a desktop, 0 it does not say (SMBIOS 3.6, 7.4.1) */
int pc_kind(void) {
    static int k = -1; u8 *e, *s; if (k >= 0) return k; k = 0; if (!(s = smb(3, &e))) return 0;
    switch (s[5] & 127) { case 8: case 9: case 10: case 11: case 14: case 30: case 31: case 32: k = 1; break; case 3: case 4: case 5: case 6: case 7: case 13: case 15: case 16: case 24: case 35: case 36: k = 2; } return k;
}
const char *pc_word(void) { return pc_kind() == 2 ? "PC" : "laptop"; }
static int gigabyte(void) { u8 *e, *s = smb(2, &e), *p; int n; if (!s) return 0; n = s[4]; for (p = s + s[1]; n > 1 && p < e; n--) p += strlen((char *)p) + 1; if (n != 1 || p + 8 >= e) return 0; for (n = 0; n < 8 && (p[n] | 32) == "gigabyte"[n]; n++); return n == 8; }
#endif
/* ---- the chip on the board ---- */
enum { SIO = 0x2E, FANS = 6 }; static int chip, base, special, full; static int b_t[6], b_r[FANS], b_n;
static u8 was_ctl[FANS], was_duty[FANS]; static const u8 r_fan[] = { 0x0D, 0x0E, 0x0F, 0x80, 0x82, 0x4C }, r_fanx[] = { 0x18, 0x19, 0x1A, 0x81, 0x83, 0x4D }, r_ctl[] = { 0x15, 0x16, 0x17, 0x7F, 0xA7, 0xAF }, r_duty[] = { 0x63, 0x6B, 0x73, 0x7B, 0xA3, 0xAB };
static void s_in(void) { outb_(SIO, 0x87); outb_(SIO, 0x01); outb_(SIO, 0x55); outb_(SIO, 0x55); }
static void s_out(void) { outb_(SIO, 2); outb_(SIO + 1, 2); }
static int s_rd(int r) { outb_(SIO, r); return inb_(SIO + 1); }
static void s_wr(int r, int v) { outb_(SIO, r); outb_(SIO + 1, v); }
static int e_rd(int r) { outb_(base, r); return inb_(base + 1); }
static void e_wr(int r, int v) { outb_(base, r); outb_(base + 1, v); }
/* another part of the chip may use the same registers at the same time, over a line of its own; it waits meanwhile */
static void alone(int on) { if (special < 0 || !(special & 6)) return; s_in(); s_wr(7, 4); s_wr(0xF3, on ? special & ~6 : special); s_out(); }
static int find_chip(void *a) {
    int id; s_in(); id = s_rd(0x20) << 8 | s_rd(0x21); if (id != 0x8689 && id != 0x8628 && id != 0x8620) { s_out(); return id; }
    s_wr(7, 4); if (s_rd(0x30) & 1) { base = (s_rd(0x60) << 8 | s_rd(0x61)) & ~7; special = id == 0x8689 ? s_rd(0xF3) : -1; } s_out();
    if (base < 0x100 || base > 0xFFF0) { base = 0; return id; } base += 5; alone(1); if (e_rd(0x58) != 0x90) base = 0; alone(0); if (base) chip = id; return id;
}
static int read_chip(void *a) {
    int i, v; alone(1); for (i = 0; i < 6; i++) { v = (signed char)e_rd(0x29 + i); b_t[i] = v > 0 && v < 120 ? v : -1; } b_n = 0;
    for (i = 0; i < FANS; i++) { v = e_rd(r_fan[i]) | e_rd(r_fanx[i]) << 8; v = v == 0 || v == 0xFFFF ? 0 : 675000 / v; if (v > 30000) v = 0; b_r[i] = v; if (v > b_n) b_n = v; } alone(0); return 1;
}
static int full_chip(void *a) {
    int on = a != 0, i, ok = 0; if (on == full) return 1; alone(1);
    for (i = 0; i < FANS; i++) if (on) { was_ctl[i] = e_rd(r_ctl[i]); was_duty[i] = e_rd(r_duty[i]); e_wr(r_duty[i], 255); e_wr(r_ctl[i], was_ctl[i] & 127); ok += e_rd(r_duty[i]) == 255 && !(e_rd(r_ctl[i]) & 128); } else { e_wr(r_duty[i], was_duty[i]); e_wr(r_ctl[i], was_ctl[i]); ok++; }
    alone(0); full = on; return ok;
}
#ifndef BOARD_TEST
static int looked; static int nv_heat = -1;
/* on the thread that also asks ACPI. Back: the fastest fan, -1 no chip */
int board_read(void) {
    if (!looked) { int r = 0; looked = 1; special = -1; if (pc_kind() == 2 && gigabyte()) r = guarded(find_chip, 0, "the board's sensors"); if (r) klog("board: sensor chip %04x%s, readings at %x\n", r, chip ? "" : ", not one that is known here", base); }
    if (chip && guarded(read_chip, 0, "the board's sensors") == -1000) chip = 0; return chip ? b_n : -1;
}
int board_full(int on) { int r; if (!chip) return 0; r = guarded(full_chip, on ? (void *)1 : 0, "the fans"); klog("fan: the board's, %s: %d of %d\n", on ? "full speed" : "by their curves again", r, FANS); return r > 0; }
int board_there(void) { return chip; }
/* a line for each that says something */
void board_show(void) {
    int i, any = 0; if (!chip) return; printf(T_SUB "%-12s" T_TEXT, "board"); for (i = 0; i < 6; i++) if (b_t[i] > 0) printf("%s%d\xc2\xb0""C", any++ ? ", " : "", b_t[i]); printf("  (IT%04XE)\n", chip);
    printf(T_SUB "%-12s" T_TEXT, "fans"); for (any = i = 0; i < FANS; i++) if (b_r[i]) printf("%s%d: %d", any++ ? ", " : "", i + 1, b_r[i]); printf(any ? " turns a minute%s\n" : "none turns%s\n", full ? T_GW ", full speed asked for" T_TEXT : "");
}
/* ---- an NVIDIA card ---- */
static u32 nv_id, nv_bar; static int nv_looked;
static int nv(void) {
    int b, f; if (nv_looked) return nv_bar != 0; nv_looked = 1; for (b = 0; b < 256 && !nv_id; b++) { u32 id = laihost_pci_readd(0, b, 0, 0, 0); if ((id & 0xffff) != 0x10DE || laihost_pci_readd(0, b, 0, 0, 8) >> 24 != 3) continue; nv_id = id >> 16; if (laihost_pci_readd(0, b, 0, 0, 4) & 2) nv_bar = laihost_pci_readd(0, b, 0, 0, 0x10) & ~15u; }
    if (nv_bar && !(mapped(nv_bar) && mapped(nv_bar + 0x20460) && mapped(nv_bar + 0x616330 + 0x1800))) nv_bar = 0; if (nv_id) klog("graphics: NVIDIA %04x, registers at %x, chip %08x\n", nv_id, nv_bar, nv_bar ? *(volatile u32 *)(u64)nv_bar : 0); return nv_bar != 0;
}
int nv_kind(void) { nv(); return (int)nv_id; }                      /* the number of its kind, 0: no NVIDIA card */
static u32 nr(u32 r) { return *(volatile u32 *)((u64)nv_bar + r); }
/* Has the card still memory locked for its own processor (WPR2), from a driver that ran since it got power? Then that processor cannot be started again: NVIDIA's driver looks in the same place (kgspIsWpr2Up_GB100), but only after it has
 * begun, and then the card is in nobody's hands. Here it is only read. Only for the generation of the RTX 50 (chip 1b.). 1: yes, 0: no, -1: it does not say */
enum { WPR2_HI = 0x88a828 }; static int nv_locked_(void *a) { u32 v = nr(WPR2_HI); return v == ~0u || v >> 16 == 0xBADF ? -1 : v >> 4 != 0; }
int nv_locked(void) { int r; if (!nv() || nr(0) >> 24 != 0x1B || !mapped(nv_bar + WPR2_HI)) return -1; r = guarded(nv_locked_, 0, "the graphics card"); return r == -1000 ? -1 : r; }
/* What the card's security processor (FSP) says about itself, into o: whether it has come up by itself (255: yes), and its four notes about the last order it got, 0 before the first one. NVIDIA's driver prints the same after a
 * refusal (kfspDumpDebugState_GB100); here it is known before anything is asked of the card. Only read. 1: it is so, 0: it does not say */
enum { FSP_UP = 0xad00bc, FSP_NOTE = 0x8f0320 }; static int nv_fsp_(void *a) { u32 *o = a; int i; o[0] = nr(FSP_UP); for (i = 0; i < 4; i++) o[1 + i] = nr(FSP_NOTE + i * 4); return 1; }
int nv_fsp(u32 *o) { if (!nv() || nr(0) >> 24 != 0x1B || !mapped(nv_bar + FSP_UP) || !mapped(nv_bar + FSP_NOTE)) return 0; return guarded(nv_fsp_, o, "the graphics card") == 1; }
static int nv_heat_(void *a) { u32 v = nr(0x20460); int t = (int)(v & 0x1FFF8) >> 8; return v >> 16 == 0xBADF || !(v & 0x20000000) || t < 5 || t > 125 ? -1 : t; }
/* degrees, -1: it does not say */
int gpu_temp(void) { int nv_degrees(void), d = nv_degrees(); static u64 at; u64 t = ticks_ms(); if (sys.safemode || sys.installer) return -1; if (d != -1) return d < 0 ? -1 : d;      /* new cards have no open register for it, but their driver knows */
    if (at && t < at) return nv_heat; at = t + 2000; if (nv() && (nv_heat = guarded(nv_heat_, 0, "the graphics card")) == -1000) nv_bar = 0, nv_heat = -1; return nv_heat; }
/* Which of its outputs draws a picture h lines high: the line that is being drawn is counted there, and so are the pictures. A fiftieth of a second of watching */
static int nv_head(int h) { u32 most[4]; int i; u64 e = ticks_ms() + 22; memset(most, 0, sizeof most); while (ticks_ms() < e) for (i = 0; i < 4; i++) { u32 v = nr(0x616330 + i * 0x800); if (v >> 16 != 0xBADF && (v & 0xFFFF) > most[i]) most[i] = v & 0xFFFF; } for (i = 0; i < 4; i++) if ((int)most[i] >= h && (int)most[i] < h + h / 5) return i; return -1; }
static int nv_h_; static int nv_head_(void *a) { return nv_head(nv_h_); }
void gpu_report(void) { int i; if (!nv_id && !nv()) if (!nv_id) return; printf("graphics 10de:%04x, registers at %08x", nv_id, nv_bar); if (nv_bar) { printf(", chip %08x, heat %08x, lines", nr(0), nr(0x20460)); for (i = 0; i < 4; i++) printf(" %08x", nr(0x616330 + i * 0x800)); } printf("\nIts outputs are run by its firmware; sildenOS only reads here.\n"); }
int amd_pictures(int w, int h, u32 *n);
/* How many pictures a second an output really shows, * 10: counted by the chip. 0: not known (yet). Asked again and again; the longer, the more exact */
int monitor_rate(int w, int h) {
    static struct { int w, h, src, head; u32 n0; u64 t0, last; } m[4]; int i, k; u32 n = 0; u64 t = ticks_ms(), d; if (sys.safemode || sys.installer) return 0;
    for (i = 0; i < 4 && (m[i].w != w || m[i].h != h); i++); if (i == 4) for (i = k = 0; k < 4; k++) if (m[k].last < m[i].last) i = k; if (m[i].w != w || m[i].h != h || t - m[i].last > 5000 || t - m[i].t0 > 60000) { m[i].w = w; m[i].h = h; m[i].t0 = 0; m[i].src = 0; }
    m[i].last = t; if (!m[i].src) { m[i].src = -1; if (amd_pictures(w, h, &n)) m[i].src = 1; else if (nv()) { nv_h_ = h; m[i].head = guarded(nv_head_, 0, "the graphics card"); if (m[i].head >= 0) m[i].src = 2; else if (m[i].head == -1000) nv_bar = 0; } }
    if (m[i].src < 0) return 0; if (m[i].src == 1) { if (!amd_pictures(w, h, &n)) { m[i].src = 0; return 0; } } else n = nr(0x616330 + m[i].head * 0x800) >> 16;
    if (!m[i].t0) { m[i].t0 = t; m[i].n0 = n; return 0; } d = t - m[i].t0; if (d < 900) return 0; n = n - m[i].n0 & 0xFFFF; k = (int)(((u64)n * 10000 + d / 2) / d); if (k < 200 || k > 6000) { m[i].t0 = 0; return 0; } return k;
}
#endif
