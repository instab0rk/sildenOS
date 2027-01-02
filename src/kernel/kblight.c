/* The lights of a keyboard with the open firmware QMK, in one colour over all of it: the main colour of what the case shows (rgb.c). QMK takes colours by the protocol of VIA, in reports of 32 bytes on a part of its own ("raw HID", page FF60, use 61),
 * which a firmware without VIA does not have; then nothing is sent, and the log says what the keyboard is. So far only Glorious' GMMK Pro (320f:5044) is looked at. Nothing is saved in the keyboard: without power it forgets the colour (9, id_custom_save, and everything that
 * changes keys or starts its loader never leaves here). Test: tests/host/kblight_test.sh */
#include "kernel.h"
#include "usb.h"
int usb_ctl(Io *u, int type, int req, int val, int idx, void *d, int len); extern int usb_born;
enum { SET = 7, MATRIX = 3, BRIGHT = 1, EFFECT = 2, COLOR = 4, SOLID = 1 };
static struct { Io *u; EFI_HANDLE h; int in, out, via; } K; static int seen_ = -1, want_ = -1, now_ = -1; static u64 next_;
static int say(const u8 *m, int n, u8 *back) {
    u8 b[32]; u64 len = 32; u32 st = 0; int i; if (!K.u || (m[0] != 1 && m[0] != SET)) return 0; memset(b, 0, 32); memcpy(b, m, n); if (EFI_ERR(K.u->SyncInt(K.u, K.out, b, &len, 60, &st))) return 0;      /* each is answered with itself, and that has to be fetched, or the next answer is the old one */
    for (i = 0; i < 4; i++) { len = 32; memset(b, 0, 32); if (EFI_ERR(K.u->SyncInt(K.u, K.in, b, &len, 60, &st))) return 0; if (b[0] == m[0]) break; } if (back) memcpy(back, b, 32); return i < 4;
}
/* what is at the USB: the keyboard, for the log, and its part for colours */
static void look_(void) {
    EFI_GUID g = { 0x2B2F68D6, 0x0CD2, 0x44cf, { 0x8E, 0x8B, 0xBB, 0xA2, 0x0B, 0x1B, 0x5B, 0x75 } }; EFI_HANDLE *h; u64 n = 0, i; static u8 d[512]; u8 t[18]; int k; static int told; K.u = 0; if (EFI_ERR(BS->LocateHandleBuffer(2, &g, 0, &n, &h))) return;
    for (i = 0; i < n; i++) {
        Io *u = proto(h[i], g); Iface f; int page = 0, use = 0, raw = 0, in = 0, out = 0, top = 0; char s[200] = ""; if (!u || EFI_ERR(u->GetIf(u, &f)) || f.Class != 3 || !usb_ctl(u, 0x80, 6, 0x0100, 0, t, 18) || t[8] != 0x0F || t[9] != 0x32 || t[10] != 0x44 || t[11] != 0x50) continue;
        memset(d, 0, sizeof d); usb_ctl(u, 0x81, 6, 0x2200, f.Num, d, 500); for (k = 0; k < 500; ) { int z = d[k] & 3, v = 0, j; if (z == 3) z = 4; for (j = 0; j < z && j < 2; j++) v |= d[k + 1 + j] << 8 * j; if (!d[k]) break; if ((d[k] & 0xFC) == 4) page = v; else if ((d[k] & 0xFC) == 8 && !top) use = v; else if ((d[k] & 0xFC) == 0xA0) { if (!top++) { if (page == 0xFF60 && use == 0x61) raw = 1; if (strlen(s) < 180) sprintf(s + strlen(s), " %04x/%02x", page, use); } } else if ((d[k] & 0xFC) == 0xC0) top--; k += 1 + z; }
        for (k = 0; k < f.nEp; k++) { End e; if (!EFI_ERR(u->GetEp(u, k, &e)) && (e.Attr & 3) == 3) { if (e.Addr & 0x80) in = e.Addr; else out = e.Addr; } }
        if (told < 6) { u16 *w = 0; char m[40] = ""; if (t[14] && !EFI_ERR(u->GetStr(u, 0x409, t[14], &w)) && w) { for (k = 0; k < 39 && w[k]; k++) m[k] = w[k] < 127 && w[k] > 31 ? (char)w[k] : '?'; m[k] = 0; BS->FreePool(w); } told++; klog("keyboard lights: %04x:%04x, version %x.%02x, maker \"%s\", part %d has%s, in %02x, out %02x\n", 0x320F, 0x5044, t[13], t[12], m, f.Num, s, in, out); }
        if (raw && in && out) K.u = u, K.h = h[i], K.in = in, K.out = out;
    } BS->FreePool(h);
    if (K.u) { u8 q[1] = { 1 }, b[32]; if (!say(q, 1, b)) { klog("keyboard lights: it does not answer\n"); K.u = 0; return; } K.via = b[1] << 8 | b[2]; klog("keyboard lights: VIA's protocol %d%s\n", K.via, K.via < 11 ? ", which is too old" : ""); if (K.via < 11) K.u = 0; }
}
/* colour and brightness in percent, for all keys */
void kb_light(u32 c, int bright) { want_ = (int)((c & 0xFFFFFF) | (u32)(bright * 127 / 100) << 24); next_ = 0; }
static int send_(u32 w) {
    int r = w >> 16 & 255, g = w >> 8 & 255, b = w & 255, hi = r > g ? r : g, lo = r < g ? r : g, h = 0, s, v; if (b > hi) hi = b; if (b < lo) lo = b; if (hi > lo) h = hi == r ? 43 * (g - b) / (hi - lo) : hi == g ? 85 + 43 * (b - r) / (hi - lo) : 171 + 43 * (r - g) / (hi - lo); s = hi ? 255 * (hi - lo) / hi : 0; v = hi * (int)(w >> 24 & 127) / 127;
    { u8 e[4] = { SET, MATRIX, EFFECT, SOLID }, c[5] = { SET, MATRIX, COLOR, (u8)h, (u8)s }, l[4] = { SET, MATRIX, BRIGHT, (u8)v }; return say(e, 4, 0) && say(c, 5, 0) && say(l, 4, 0); }
}
void kb_tick(void) {
    EFI_GUID g = { 0x2B2F68D6, 0x0CD2, 0x44cf, { 0x8E, 0x8B, 0xBB, 0xA2, 0x0B, 0x1B, 0x5B, 0x75 } }; u64 t = ticks_ms(); if (sys.safemode || sys.installer || t < 10000 || t < next_) return; next_ = t + 1000;
    if (seen_ != usb_born) { seen_ = usb_born; look_(); now_ = -1; } if (K.u && proto(K.h, g) != K.u) { K.u = 0; seen_ = -1; return; }
    if (K.u && want_ != -1 && want_ != now_) { now_ = want_; if (!send_((u32)want_)) klog("keyboard lights: it did not take the colour\n"), K.u = 0; }
}
int kb_lights(void) { return K.u != 0; }
