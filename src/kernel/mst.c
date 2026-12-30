/* Several monitors on one line: a dock or hub in DisplayPort's mode for several (MST), asked over the side channel (dock.c) what hangs behind it. The messages: DisplayPort 1.2, 2.11; how others read
 * them: Linux, drm_dp_mst_topology.c (MIT licence). A message goes to 0x1000 of the dock, the answer comes at 0x1400 in pieces of at most 48 bytes. Test, with a dock made of paper: tests/host/mst_test.c */
#ifndef MST_TEST
#include "kernel.h"
#include "mst.h"
int dock_get(u32 at, u8 *b, int n); int dock_put(u32 at, u8 *b, int n);
#endif
static char mst_why[80]; const char *mst_error(void) { return mst_why; }
static u8 crc4(const u8 *b, int nibbles) { int i, r = 0; for (i = 0; i < nibbles * 4 + 4; i++) { r = r << 1 | (i < nibbles * 4 ? b[i >> 3] >> (7 - (i & 7)) & 1 : 0); if (r & 16) r ^= 0x13; } return (u8)r; }
static u8 crc8(const u8 *b, int n) { int i, r = 0; for (i = 0; i < n * 8 + 8; i++) { r = r << 1 | (i < n * 8 ? b[i >> 3] >> (7 - (i & 7)) & 1 : 0); if (r & 256) r ^= 0x1D5; } return (u8)r; }
static int put_all(u32 at, u8 *b, int n) { int i, k; for (i = 0; i < n; i += k) { k = n - i > 16 ? 16 : n - i; if (dock_put(at + i, b + i, k) < 0) return 0; } return 1; }
/* an answer that is ready: 0x2003, and in older ones 0x201. Taking note of it makes room for the next piece */
static int ready(void) { u8 a = 0, b = 0; dock_get(0x2003, &a, 1); dock_get(0x201, &b, 1); return (a | b) & 16; }
static void noted(void) { u8 x = 16, b = 0; dock_get(0x2003, &b, 1); dock_put(b & 16 ? 0x2003 : 0x201, &x, 1); }      /* only one of them: in between the next piece may have come */
/* one question to the hub at the end of the path (lct hubs from here, rad: the ports on the way), and its answer. Back: how long that is, without the check sums, or -1 */
static int talk_mst(int lct, const u8 *rad, int all, const u8 *q, int n, u8 *o, int max) {
    u8 m[48], h; int i, k = 0, got = 0, on = 0, wait; if (n > 32 || lct < 1 || lct > 8) return -1; for (i = 0; i < 4 && ready(); i++) noted();      /* left over from somebody else */
    m[k++] = (u8)(lct << 4 | (all ? 6 : lct - 1)); for (i = 0; i < lct / 2; i++) m[k++] = (u8)(rad[i * 2] << 4 | (i * 2 + 1 < lct - 1 ? rad[i * 2 + 1] : 0));
    m[k++] = (u8)((all ? 0xC0 : q[0] == 0x10 || q[0] == 0x11 ? 0x40 : 0) | (n + 1));      /* for every hub; for those on the way */ m[k] = 0xC0; m[k] |= crc4(m, k * 2 + 1); k++; memcpy(m + k, q, n); m[k + n] = crc8(q, n); if (!put_all(0x1000, m, k + n + 1)) { strcpy(mst_why, "it does not take messages"); return -1; }
    for (wait = 0; wait < 1500; wait++) {
        int len, b; if (!ready()) { udelay(1000); continue; } if (dock_get(0x1400, m, 48) < 48) { strcpy(mst_why, "its answer cannot be read"); return -1; }
        h = (u8)(3 + (m[0] >> 4) / 2); len = m[h - 2] & 63; b = m[h - 1]; if (h > 10 || len < 2 || h + len > 48 || (b & 15) != crc4(m, h * 2 - 1) || crc8(m + h, len - 1) != m[h + len - 1]) { noted(); strcpy(mst_why, "its answer is damaged"); return -1; }
        if (b & 128) got = 0, on = 1; if (on) { for (i = 0; i < len - 1; i++) if (got < max) o[got++] = m[h + i]; } noted(); if (!on || !(b & 64)) continue;
        if ((o[0] & 127) != q[0]) { on = 0; continue; } if (o[0] & 128) { snprintf(mst_why, sizeof mst_why, "it says no, reason %d", got > 17 ? o[17] : 0); return -1; } return got;
    }
    strcpy(mst_why, "it does not answer messages"); return -1;
}
/* what hangs on the hub at the end of that path, and on the hubs behind it */
static int look(int lct, const u8 *rad, MstPort *o, int n, int max) {
    u8 q = 1, a[400], r[8]; int g = -1, i, at = 18, ports; for (i = 0; i < 3 && lct < 7 && g < 18; i++) g = talk_mst(lct, rad, 0, &q, 1, a, sizeof a); if (g < 18) return lct == 1 ? -1 : n; ports = a[17] & 15;
    for (i = 0; i < ports && at + 2 <= g; i++) {
        int in = a[at] >> 7, kind = a[at] >> 4 & 7, port = a[at] & 15, s = a[at + 1]; at += in ? 2 : 20; if (in || at > g || !(s & 0x40)) continue;
        if (s & 0x80 && kind == 2) { memset(r, 0, 8); memcpy(r, rad, lct - 1); r[lct - 1] = (u8)port; n = look(lct + 1, r, o, n, max); continue; }
        if ((kind != 3 && kind != 4) || n == max) continue; memset(&o[n], 0, sizeof *o); o[n].lct = (u8)lct; memcpy(o[n].rad, rad, 8); o[n].port = (u8)port; o[n].kind = (u8)kind; n++; }
    return n;
}
/* a block of the monitor's description, 16 bytes at a time */
static int block(MstPort *p, int from, u8 *e) {
    int i, k, g, s = 0; for (i = 0; i < 128; i += 16) { u8 q[8], a[64]; q[0] = 0x22; q[1] = (u8)(p->port << 4 | 1); q[2] = 0x50; q[3] = 1; q[4] = (u8)(from + i); q[5] = 0x10; q[6] = 0x50; q[7] = 16;
        for (k = 0; k < 3; k++) if ((g = talk_mst(p->lct, p->rad, 0, q, 8, a, sizeof a)) >= 19 && a[2] == 16) break; if (k == 3) return 0; memcpy(e + i, a + 3, 16); }
    for (i = 0; i < 128; i++) s += e[i]; return !(s & 255) && (from || (!e[0] && e[1] == 255 && e[7] == 0));
}
/* The dock into the mode for several, and what is there. Back: how many monitors, -1: it cannot do that, or does not answer (mst_error). The line must be dark, and the side channel ours */
int mst_find(MstPort *o, int max) {
    static const u8 none[8] = { 0 }; u8 m = 0, x, q[2], a[64]; int i, n, g; mst_why[0] = 0; if (dock_get(0x21, &m, 1) != 1 || !(m & 1)) { strcpy(mst_why, "it can feed one monitor only"); return -1; }
    x = 0; dock_put(0x111, &x, 1); udelay(20000); x = 1; dock_put(0x600, &x, 1); udelay(5000); x = 7;      /* several; it may speak up by itself, for mst_changed(); a PC is at this end */
    if (dock_put(0x111, &x, 1) < 0) { strcpy(mst_why, "it does not go into the mode for several"); return -1; } udelay(20000);
    q[0] = 0x14; talk_mst(1, none, 1, q, 1, a, sizeof a); if ((n = look(1, none, o, 0, max)) < 0) return -1;      /* first: forget what others wanted to show */
    for (i = 0; i < n; i++) { MstPort *p = &o[i]; p->size = block(p, 0, p->ed) ? p->ed[126] && block(p, 128, p->ed + 128) ? 256 : 128 : 0; q[0] = 0x10; q[1] = (u8)(p->port << 4); if ((g = talk_mst(p->lct, p->rad, 0, q, 2, a, sizeof a)) >= 6) p->full = a[2] << 8 | a[3], p->free = a[4] << 8 | a[5]; }
    return n;
}
/* Which of the 64 places of the line belong to picture id: into the dock's table. Then the graphics chip changes over (dcn.c), the dock says that it saw that, and the hubs on the way hear how much it is */
int mst_payload(MstPort *p, int id, int start, int slots) { u8 b[3], x = 1; int i; dock_put(0x2C0, &x, 1); b[0] = (u8)id; b[1] = (u8)start; b[2] = (u8)slots; if (dock_put(0x1C0, b, 3) < 0) return 0; for (i = 0; i < 40; i++) { if (dock_get(0x2C0, &x, 1) == 1 && x & 1) return 1; udelay(5000); } return 0; }
int mst_act(void) { u8 x; int i; for (i = 0; i < 100; i++) { if (dock_get(0x2C0, &x, 1) == 1 && x & 2) return 1; udelay(5000); } return 0; }
int mst_allocate(MstPort *p, int id, int pbn) { u8 q[5], a[64]; int i; q[0] = 0x11; q[1] = (u8)(p->port << 4); q[2] = (u8)id; q[3] = (u8)(pbn >> 8); q[4] = (u8)pbn; for (i = 0; i < 3; i++) if (talk_mst(p->lct, p->rad, 0, q, 5, a, sizeof a) >= 4) return 1; return 0; }
/* The dock says by itself when something is plugged in or pulled out (0x201, bit 5: a message at 0x1600). It gets its answer, and then it is asked what is there now. 1: something else than the n of p */
int mst_changed(const MstPort *p, int n) {
    static const u8 none[8] = { 0 }; static MstPort o[8]; u8 a = 0, b = 0, m[48], h, r[5]; int i; dock_get(0x201, &b, 1); if (!(b & 32)) { dock_get(0x2003, &a, 1); if (!(a & 32)) return 0; }
    if (dock_get(0x1600, m, 48) == 48 && (h = (u8)(3 + (m[0] >> 4) / 2)) < 11) { r[0] = 0x10; r[1] = 2; r[2] = 0xC0 | (m[h - 1] & 16); r[2] |= crc4(r, 5); r[3] = m[h] & 127; r[4] = crc8(r + 3, 1); m[0] = 32; dock_put(b & 32 ? 0x201 : 0x2003, m, 1); dock_put(0x1200, r, 5); } else m[0] = 32, dock_put(b & 32 ? 0x201 : 0x2003, m, 1);
    if ((i = look(1, none, o, 0, 8)) < 0) return 0; if (i != n) return 1; while (i--) if (o[i].lct != p[i].lct || o[i].port != p[i].port || memcmp(o[i].rad, p[i].rad, 8)) return 1; return 0;
}
void mst_end(void) { u8 x = 0; dock_put(0x111, &x, 1); udelay(20000); }
