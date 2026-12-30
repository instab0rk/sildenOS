/* src/kernel/mst.c against a dock made of paper: monitors at two of its ports, a hub at the third with another two; answers in pieces, late, damaged, or none.
 * gcc -w -O1 -fsanitize=address,undefined -Isrc/kernel -o /tmp/mt tests/host/mst_test.c && /tmp/mt */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef unsigned char u8; typedef unsigned short u16; typedef unsigned u32; typedef unsigned long long u64;
#define MST_TEST
static u8 D[0x3000], ans[600]; static int alen, asent, piece = 40, slow, hurt, mute, can = 1, bad, wait_, one201; static void udelay(u64 u) { if (wait_ > 0) wait_ -= (int)(u / 1000); }
/* made the other way round than in mst.c, with the tables of the standard's polynomials: x^4+x+1, x^8+x^7+x^6+x^4+x^2+1 */
static int crc(const u8 *b, int bits, int poly, int deg) { static u8 t[1024]; int i, k, v = 0; memset(t, 0, sizeof t); for (i = 0; i < bits; i++) t[i] = b[i / 8] >> (7 - i % 8) & 1; for (i = 0; i < bits; i++) if (t[i]) for (k = 0; k <= deg; k++) t[i + k] ^= poly >> (deg - k) & 1; for (i = 0; i < deg; i++) v = v * 2 + t[bits + i]; return v; }
static void next(void) { int n = alen - asent > piece ? piece : alen - asent, h = 3; u8 *m = D + 0x1400; memset(m, 0, 48); m[0] = 0x10; m[1] = (u8)(n + 1); m[2] = (u8)((asent ? 0 : 128) | (asent + n == alen ? 64 : 0)); m[2] |= crc(m, 20, 0x13, 4); memcpy(m + h, ans + asent, n); m[h + n] = (u8)crc(m + h, n * 8, 0x1D5, 8); if (hurt) m[h] ^= 1, hurt--; asent += n; D[one201 ? 0x201 : 0x2003] |= 16; }
static void edid_of(int id, u8 *e) { int i, s = 0; memset(e, 0, 256); memset(e + 1, 255, 6); e[12] = (u8)id; e[126] = id & 1; for (i = 0; i < 127; i++) s += e[i]; e[127] = (u8)-s; e[128] = 2; e[130] = (u8)id; e[255] = (u8)-(2 + id); }
static int port(u8 *o, int in, int kind, int no, int msg, int there) { memset(o, 0, 20); o[0] = (u8)(in << 7 | kind << 4 | no); o[1] = (u8)(msg << 7 | there << 6); return in ? 2 : 20; }
static void asked(void) {
    u8 *m = D + 0x1000, *b; int lct = m[0] >> 4, lcr = m[0] & 15, h = 3 + lct / 2, len = m[h - 2] & 63, all = m[h - 2] >> 7, hub, i; u8 e[256]; b = m + h; alen = asent = 0; if (mute) return;
    if ((m[h - 1] & 15) != crc(m, h * 8 - 4, 0x13, 4) || b[len - 1] != crc(b, (len - 1) * 8, 0x1D5, 8) || (m[h - 1] & 0xC0) != 0xC0 || lcr != (all ? 6 : lct - 1) || !(D[0x111] & 1)) { bad++; return; }
    hub = lct == 1 ? 0 : lct == 2 && m[1] == 0x30 ? 1 : -1; if (hub < 0) { bad++; return; } ans[0] = b[0]; alen = 1;
    if (b[0] == 1) { memset(ans + 1, 0x55, 16); alen = 18; if (!hub) { ans[17] = 5; alen += port(ans + alen, 1, 1, 0, 1, 1); alen += port(ans + alen, 0, 3, 1, 0, 1); alen += port(ans + alen, 0, 4, 2, 0, 1); alen += port(ans + alen, 0, 2, 3, 1, 1); alen += port(ans + alen, 0, 0, 4, 0, 0); } else { ans[17] = 3; alen += port(ans + alen, 1, 1, 0, 1, 1); alen += port(ans + alen, 0, 3, 8, 0, 1); alen += port(ans + alen, 0, 3, 9, 0, 1); } }
    else if (b[0] == 0x22) { if (b[1] % 16 != 1 || b[2] != 0x50 || b[3] != 1 || b[5] != 0x10 || b[6] != 0x50) bad++; edid_of(hub * 16 + (b[1] >> 4), e); ans[1] = b[1] >> 4; ans[2] = b[7]; for (i = 0; i < b[7]; i++) ans[3 + i] = e[b[4] + i]; alen = 3 + b[7]; }
    else if (b[0] == 0x10) { ans[1] = b[1]; ans[2] = 10; ans[3] = 0; ans[4] = 9; ans[5] = 1; alen = 6; } else if (b[0] == 0x14) { if (!all) bad++; } else { ans[0] |= 128; alen = 19; }
    wait_ = slow; if (!wait_) next();
}
static int dock_get(u32 at, u8 *b, int n) { if (alen && !asent && !wait_) next(); if (at == 0x21) { *b = (u8)can; return 1; } memcpy(b, D + at, n); return n; }
static int dock_put(u32 at, u8 *b, int n) { static int full; if (n > 16) bad++; if (at == 0x2003 || at == 0x201) { int was = D[at]; D[at] &= ~*b; if (*b & was & 16 && asent && asent < alen) next(); return n; } memcpy(D + at, b, n); if (at >= 0x1000 && at < 0x1030) { int h = 3 + (D[0x1000] >> 4) / 2, len = D[0x1000 + h - 2] & 63; if ((int)at - 0x1000 + n >= h + len) asked(); } return n; }
#include "mst.h"
#include "mst.c"
static int run(const char *name, int want) {
    static const int id[4] = { 1, 2, 24, 25 }; static MstPort p[6]; int i, n = mst_find(p, 6), ok = n == want && !bad; for (i = 0; ok && i < n; i++) { u8 e[256]; edid_of(id[i], e); ok = p[i].size == (id[i] & 1 ? 256 : 128) && !memcmp(p[i].ed, e, p[i].size) && p[i].full == 2560 && p[i].free == 2305; } mst_end();
    printf("%s %s: %d monitors %s\n", ok ? "ok  " : "FAIL", name, n, n < 0 ? mst_error() : ""); bad = alen = asent = 0; D[0x2003] = D[0x201] = 0; return !ok; }
int main(void) { int e = 0; e += run("a dock", 4); piece = 17; e += run("answers in small pieces", 4); piece = 40; slow = 30; e += run("slow", 4); slow = 0; one201 = 1; e += run("an older one", 4); one201 = 0; D[0x2003] = 16; e += run("an old answer lies there", 4); mute = 1; e += run("silent", -1); mute = 0; can = 0; e += run("one monitor only", -1); can = 1; hurt = 2; e += run("damaged twice", 4); hurt = 99; e += run("always damaged", -1); printf(e ? "FAILED\n" : "ALL PASSED\n"); return e; }
