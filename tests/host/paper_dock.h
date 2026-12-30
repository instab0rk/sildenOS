/* A dock made of paper for mst_test.c and dcn_test.c: monitors at two of its ports, a hub at the third with another two. D: its registers (DPCD). The side channel of the message kind only */
static u8 ans[600]; static int alen, asent, piece = 40, slow, hurt, mute, can = 1, bad, wait_, one201;
/* made the other way round than in mst.c, with the tables of the standard's polynomials: x^4+x+1, x^8+x^7+x^6+x^4+x^2+1 */
static int crc(const u8 *b, int bits, int poly, int deg) { static u8 t[1024]; int i, k, v = 0; memset(t, 0, sizeof t); for (i = 0; i < bits; i++) t[i] = b[i / 8] >> (7 - i % 8) & 1; for (i = 0; i < bits; i++) if (t[i]) for (k = 0; k <= deg; k++) t[i + k] ^= poly >> (deg - k) & 1; for (i = 0; i < deg; i++) v = v * 2 + t[bits + i]; return v; }
static int given[4], gport[4], fewer;      /* what each picture got; fewer: only the first monitor is there */
static void next(void) { int n = alen - asent > piece ? piece : alen - asent, h = 3; u8 *m = D + 0x1400; memset(m, 0, 48); m[0] = 0x10; m[1] = (u8)(n + 1); m[2] = (u8)((asent ? 0 : 128) | (asent + n == alen ? 64 : 0)); m[2] |= crc(m, 20, 0x13, 4); memcpy(m + h, ans + asent, n); m[h + n] = (u8)crc(m + h, n * 8, 0x1D5, 8); if (hurt) m[h] ^= 1, hurt--; asent += n; D[one201 ? 0x201 : 0x2003] |= 16; }
static void edid_of(int id, u8 *e) { int i, s = 0; memset(e, 0, 256); memset(e + 1, 255, 6); e[12] = (u8)id; e[126] = id & 1; if (id < 3) { static const u8 t[2][18] = {{ 0x54, 0xD0, 0, 0xA0, 0xF0, 0x38, 0x38, 0x40, 0x30, 0x20, 0x35, 0, 0, 0, 0, 0, 0, 0x1A }, { 0x02, 0x3A, 0x80, 0x18, 0x71, 0x38, 0x2D, 0x40, 0x58, 0x2C, 0x45, 0, 0, 0, 0, 0, 0, 0x1E }}; memcpy(e + 54, t[id - 1], 18); }      /* 1: 3840 x 1080, 120 a second; 2: Full HD */
    for (i = 0; i < 127; i++) s += e[i]; e[127] = (u8)-s; e[128] = 2; e[130] = (u8)id; e[255] = (u8)-(2 + id); }
static int port(u8 *o, int in, int kind, int no, int msg, int there) { memset(o, 0, 20); o[0] = (u8)(in << 7 | kind << 4 | no); o[1] = (u8)(msg << 7 | there << 6); return in ? 2 : 20; }
static void asked(void) {
    u8 *m = D + 0x1000, *b; int lct = m[0] >> 4, lcr = m[0] & 15, h = 3 + lct / 2, len = m[h - 2] & 63, all = m[h - 2] >> 7, hub, i; u8 e[256]; b = m + h; alen = asent = 0; if (mute) return;
    if ((m[h - 1] & 15) != crc(m, h * 8 - 4, 0x13, 4) || b[len - 1] != crc(b, (len - 1) * 8, 0x1D5, 8) || (m[h - 1] & 0xC0) != 0xC0 || lcr != (all ? 6 : lct - 1) || !(D[0x111] & 1)) { bad++; return; }
    hub = lct == 1 ? 0 : lct == 2 && m[1] == 0x30 ? 1 : -1; if (hub < 0) { bad++; return; } ans[0] = b[0]; alen = 1;
    if (b[0] == 1) { memset(ans + 1, 0x55, 16); alen = 18; if (!hub) { ans[17] = 5; alen += port(ans + alen, 1, 1, 0, 1, 1); alen += port(ans + alen, 0, 3, 1, 0, 1); alen += port(ans + alen, 0, 4, 2, 0, 1); alen += port(ans + alen, 0, 2, 3, 1, 1); alen += port(ans + alen, 0, 0, 4, 0, 0); } else { ans[17] = 3; alen += port(ans + alen, 1, 1, 0, 1, 1); alen += port(ans + alen, 0, 3, 8, 0, 1); alen += port(ans + alen, 0, 3, 9, 0, 1); } }
    else if (b[0] == 0x22) { if (b[1] % 16 != 1 || b[2] != 0x50 || b[3] != 1 || b[5] != 0x10 || b[6] != 0x50) bad++; edid_of(hub * 16 + (b[1] >> 4), e); ans[1] = b[1] >> 4; ans[2] = b[7]; for (i = 0; i < b[7]; i++) ans[3 + i] = e[b[4] + i]; alen = 3 + b[7]; }
    else if (b[0] == 0x11) { if (m[h - 2] >> 6 != 1 || b[2] < 1 || b[2] > 3) bad++; given[b[2] & 3] = b[3] << 8 | b[4]; gport[b[2] & 3] = hub * 16 + (b[1] >> 4); ans[1] = b[1]; ans[2] = b[2]; ans[3] = b[3]; ans[4] = b[4]; alen = 5; }
    else if (b[0] == 0x10) { ans[1] = b[1]; ans[2] = 10; ans[3] = 0; ans[4] = 9; ans[5] = 1; alen = 6; } else if (b[0] == 0x14) { if (!all) bad++; } else { ans[0] |= 128; alen = 19; }
    wait_ = slow; if (!wait_) next();
}
/* a write to its registers from 0x1000 on, or to where answers are taken note of */
static int dock_wrote(u32 at, const u8 *b, int n) { if (at == 0x2003 || at == 0x201) { int was = D[at]; D[at] &= ~*b; if (*b & was & 16 && asent && asent < alen) next(); return 1; } memcpy(D + at, b, n); if (at >= 0x1000 && at < 0x1030) { int h = 3 + (D[0x1000] >> 4) / 2, len = D[0x1000 + h - 2] & 63; if ((int)at - 0x1000 + n >= h + len) asked(); } return 1; }
