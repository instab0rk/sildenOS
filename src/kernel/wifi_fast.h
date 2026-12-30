/* What makes Wi-Fi fast, part of wifi.c: 802.11n, ac and ax (Wi-Fi 4, 5 and 6) on channels of up to 80 MHz, and many frames in one go (block ack) both ways.
 * What the card can do, and how its firmware wants to hear about it, is from Linux' mt76 (BSD-3-Clause-Clear, MediaTek Inc., Felix Fietkau, Lorenzo Bianconi) */

/* ---- frames for the network stack: buffers in a pool, and the order in which they are handed on ---- */
enum { NBUF = 2048, BUFB = 1600 };
static u8 *pool; static short pnext[NBUF]; static u16 plen[NBUF], pfree[NBUF], pq[NBUF]; static int nfree, pq_h, pq_n; static u32 pool_full;
static int pool_ready(void) { int i; if (pool) return 1; if (!(pool = malloc((u64)NBUF * BUFB))) return 0; for (nfree = 0; nfree < NBUF; nfree++) pfree[nfree] = nfree; pq_h = pq_n = 0; return 1; }
static int buf_take(void) { if (!pool_ready() || !nfree) { pool_full++; return -1; } return pfree[--nfree]; }
static void buf_free(int i) { pfree[nfree++] = i; }
static void hand_on(int i) { pq[(pq_h + pq_n++) & (NBUF - 1)] = i; }

/* ---- block ack: the access point sends up to 256 frames at once and repeats only what got lost, so they come in the wrong order. Here they wait for their turn ---- */
enum { WIN = 256, BA_WAIT = 80 };
static struct { int on, size, n, part; u16 head; u64 since; short first[WIN], last[WIN]; } rb[8]; static u32 ba_lost, ba_old;
static int seq_less(int a, int b) { return ((a - b) & 0xfff) >= 2048; }
static void rb_step(int t) { int k = rb[t].head % rb[t].size, i = rb[t].first[k]; if (i >= 0) { while (i >= 0) { int nx = pnext[i]; hand_on(i); i = nx; } rb[t].first[k] = -1; rb[t].n--; } rb[t].head = (rb[t].head + 1) & 0xfff; rb[t].part = 0; rb[t].since = ticks_ms(); }
static void rb_run(int t) { while (rb[t].n && rb[t].first[rb[t].head % rb[t].size] >= 0) rb_step(t); }
static void rb_until(int t, int seq) { int k = 0; while (rb[t].head != seq && k++ < 4096) { if (rb[t].first[rb[t].head % rb[t].size] < 0 && !rb[t].part) ba_lost++; if (!rb[t].n) { rb[t].head = seq; rb[t].part = 0; break; } rb_step(t); } rb[t].since = ticks_ms(); }
static void rb_stop(int t) { if (!rb[t].on) return; { int k = 0; while (rb[t].n && k++ < 4096) rb_step(t); } rb[t].on = 0; }
static void rb_start(int t, int seq, int size) { int i; rb_stop(t); if (size < 1 || size > WIN) size = WIN; rb[t].size = size; rb[t].head = seq & 0xfff; rb[t].n = rb[t].part = 0; rb[t].since = ticks_ms(); for (i = 0; i < WIN; i++) rb[t].first[i] = rb[t].last[i] = -1; rb[t].on = 1; }
/* a frame, or a piece of one that carries several (fmt: 0 whole, 3 first, 2 middle, 1 last piece) */
static void frame_in(int i, int t, int seq, int fmt) {
    int k, end = fmt < 2; if (t < 0 || t > 7 || !rb[t].on) { hand_on(i); return; }
    if (rb[t].part && seq != rb[t].head) rb_step(t), rb_run(t);
    if (seq_less(seq, rb[t].head)) { ba_old++; buf_free(i); return; }
    if (!seq_less(seq, (rb[t].head + rb[t].size) & 0xfff)) rb_until(t, (seq - rb[t].size + 1) & 0xfff), rb_run(t);
    if (seq == rb[t].head) { hand_on(i); if (end) rb_step(t), rb_run(t); else rb[t].part = 1; return; }
    k = seq % rb[t].size; if (rb[t].first[k] >= 0 && (fmt == 0 || fmt == 3)) { ba_old++; buf_free(i); return; }
    pnext[i] = -1; if (rb[t].first[k] < 0) { if (!rb[t].n) rb[t].since = ticks_ms(); rb[t].first[k] = i; rb[t].n++; } else pnext[rb[t].last[k]] = i; rb[t].last[k] = i;
}
/* what does not come any more is not waited for */
static void rb_late(void) { int t; u64 now = 0; for (t = 0; t < 8; t++) if (rb[t].on && rb[t].n) { if (!now) now = ticks_ms(); if (now - rb[t].since < BA_WAIT) continue; { int s = rb[t].head, k = 0; while (rb[t].first[s % rb[t].size] < 0 && k++ < rb[t].size) s = (s + 1) & 0xfff; rb_until(t, s); rb_run(t); } } }

/* ---- what we can do: 2 streams, up to 80 MHz ---- */
enum { L_OLD, L_N, L_AC, L_AX }; static int std_want = L_AX, std_now = L_AX;      /* what is wanted, and what is tried with this network: less after it did not work */
static const char *const level_name[] = { "old", "n", "ac", "ax" };
static const u8 he_mac[6] = { 0x01, 0x08, 0x00, 0x1a, 0x40, 0x00 }, he_phy[11] = { 0x44, 0x70, 0xce, 0x12, 0x0d, 0xc0, 0xb3, 0x06, 0x42, 0x3f, 0x00 }, he_ppe[6] = { 0x39, 0x1c, 0xc7, 0x71, 0x1c, 0x07 };
#define OUR_VHT_CAP (2u | 0x10 | 0x20 | 0x80 | 0x100 | 0x1000 | 3u << 13 | 7u << 23 | 1u << 28 | 1u << 29)
#define TWO_AC 0xfffa                          /* MCS 0-9 (ax: 0-11), two streams */
static int our_ht(void) { return std_now == L_OLD ? 0x01ad : W.width ? 0x09ef : 0x09ad; }
static int map_min(int a, int b) { int i, r = 0; for (i = 0; i < 8; i++) { int x = a >> i * 2 & 3, y = b >> i * 2 & 3; r |= (x == 3 || y == 3 ? 3 : x < y ? x : y) << i * 2; } return r; }
/* what both sides can do together */
static void agree(Bss *b) {
    W.ht = b->ht && b->wmm; W.vht = W.ht && b->vht && b->chan > 14 && std_now >= L_AC; W.he = W.ht && b->he && std_now >= L_AX && (b->chan <= 14 || W.vht);
    W.width = 0; W.center = W.chan; if (b->chan > 14 && W.ht && std_now > L_OLD && (b->ht_cap & 2) && (b->second == 1 || b->second == 3)) W.width = 1, W.center = W.chan + (b->second == 1 ? 2 : -2);
    if (W.vht && W.width && b->vht_width) { int c0 = W.chan >= 149 ? 149 : 36; W.width = 2; W.center = c0 + (W.chan - c0) / 16 * 16 + 6; }
    if (W.vht) { W.vht_cap = (b->vht_cap & OUR_VHT_CAP & ~(3u | 0x700 | 7u << 23)) | (b->vht_cap & 3) | (b->vht_cap & 0x100) | (b->vht_cap & 7u << 23); W.vht_rx = map_min(b->vht_rx, TWO_AC); W.vht_tx = map_min(b->vht_tx, TWO_AC); }
    if (W.he) { memcpy(W.he_mac, b->he_mac, 6); memcpy(W.he_phy, b->he_phy, 11); W.he_rx = map_min(b->he_rx, TWO_AC); W.he_op = b->he_op; W.color = b->color; }
}
static const char *level_now(void) { return W.he ? "802.11ax" : W.vht ? "802.11ac" : W.ht ? "802.11n" : "802.11a/b/g"; }
static int our_ies(u8 *f) {                     /* for the association request, in the order of the standard */
    int n = 0, h = our_ht(); if (!W.ht) return 0;
    f[n++] = 45; f[n++] = 26; f[n++] = h; f[n++] = h >> 8; f[n++] = 0x03; memset(f + n, 0, 23); f[n] = f[n + 1] = 0xff; f[n + 12] = 0x01; n += 23;
    if (W.vht) { u32 c = OUR_VHT_CAP; f[n++] = 191; f[n++] = 12; memcpy(f + n, &c, 4); n += 4; memset(f + n, 0, 8); f[n] = f[n + 4] = TWO_AC & 255; f[n + 1] = f[n + 5] = TWO_AC >> 8; n += 8; }
    if (W.he) { f[n++] = 255; f[n++] = 1 + 6 + 11 + 4 + 6; f[n++] = 35; memcpy(f + n, he_mac, 6); n += 6; memcpy(f + n, he_phy, 11); if (!W.band) f[n] = 0x22; n += 11; f[n] = f[n + 2] = TWO_AC & 255; f[n + 1] = f[n + 3] = TWO_AC >> 8; n += 4; memcpy(f + n, he_ppe, 6); n += 6; }
    return n;
}
static void read_ie(Bss *b, const u8 *ie) {      /* from beacons and answers */
    int id = ie[0], l = ie[1]; const u8 *p = ie + 2;
    if (id == 61 && l >= 2) b->second = p[1] & 4 ? p[1] & 3 : 0;
    else if (id == 191 && l >= 12) { b->vht = 1; memcpy(&b->vht_cap, p, 4); b->vht_rx = p[4] | p[5] << 8; b->vht_tx = p[8] | p[9] << 8; }
    else if (id == 192 && l >= 3) b->vht_width = p[0];
    else if (id == 255 && l >= 22 && p[0] == 35) { b->he = 1; memcpy(b->he_mac, p + 1, 6); memcpy(b->he_phy, p + 7, 11); b->he_rx = p[18] | p[19] << 8; }
    else if (id == 255 && l >= 7 && p[0] == 36) { b->he_op = p[1] | p[2] << 8 | (u32)p[3] << 16; b->color = p[4]; }
}

/* ---- the same for the firmware ---- */
static void put16(u8 *p, int v) { p[0] = v; p[1] = v >> 8; }
static u32 he_bits(void) {                      /* STA_REC_HE_CAP_* from the access point's abilities */
    static const struct { u8 phy, at, bit, to; } t[] = { { 0, 0, 0x01, 0 }, { 0, 2, 0x08, 2 }, { 0, 3, 0x02, 3 }, { 0, 4, 0x40, 4 }, { 0, 4, 0x04, 1 }, { 1, 0, 0x60, 18 }, { 1, 1, 0x20, 6 }, { 1, 1, 0x40, 13 }, { 1, 2, 0x02, 17 }, { 1, 2, 0x04, 9 }, { 1, 2, 0x08, 10 },
        { 1, 6, 0x20, 8 }, { 1, 7, 0x04, 14 }, { 1, 7, 0x40, 11 }, { 1, 7, 0x80, 12 }, { 1, 8, 0x01, 16 }, { 1, 8, 0x10, 15 }, { 1, 9, 0x02, 7 }, { 1, 9, 0x04, 19 }, { 1, 9, 0x08, 20 } };
    u32 r = 0; int i; for (i = 0; i < (int)(sizeof t / sizeof *t); i++) if ((t[i].phy ? W.he_phy : W.he_mac)[t[i].at] & t[i].bit) r |= 1u << t[i].to; return r;
}
static int fast_tlv(u8 *m, int *ntlv) {         /* STA_REC_VHT, STA_REC_HE, STA_REC_HE_V2 */
    int k = 0; const u8 *p = W.he_phy;
    if (W.vht) { put16(m, 10); put16(m + 2, 16); memcpy(m + 4, &W.vht_cap, 4); put16(m + 8, W.vht_rx); put16(m + 10, W.vht_tx); k = 16; ++*ntlv; }
    if (W.he) { u8 *h = m + k; u32 c = he_bits(); put16(h, 14); put16(h + 2, 28); memcpy(h + 4, &c, 4); h[8] = W.he_mac[1] >> 2 & 3; h[9] = W.he_mac[3] >> 3 & 3; h[10] = p[0] >> 1; h[11] = p[1] >> 4 & 1; h[12] = p[3] & 3; h[13] = p[3] >> 2 & 1; h[14] = p[3] >> 3 & 3; h[15] = p[8] >> 6 & 3; h[17] = p[1] & 15; h[18] = 2; put16(h + 20, W.he_rx); k += 28; ++*ntlv;
        h = m + k; put16(h, 0x19); put16(h + 2, 28); memcpy(h + 4, W.he_mac, 6); memcpy(h + 10, p, 11); h[21] = 2; put16(h + 22, W.he_rx); k += 28; ++*ntlv; }
    return k;
}
static int phy_bits(void) { return (W.band ? 0x08 : 0x03) | (W.ht ? 0x10 : 0) | (W.vht ? 0x20 : 0) | (W.he ? 0x40 : 0); }
static int mode_bits(void) { return W.band ? 0x01 | (W.ht ? 0x10 : 0) | (W.vht ? 0x20 : 0) | (W.he ? 0x80 : 0) : 0x06 | (W.ht ? 0x08 : 0) | (W.he ? 0x40 : 0); }
static void bss_he(int on) {                    /* BSS_INFO: 802.11ax, and the colour that tells neighbours' frames from ours */
    u8 m[4 + 16 + 8]; int rts = W.he_op >> 4 & 0x3ff, pe = W.he_op & 7; memset(m, 0, sizeof m);
    put16(m + 4, 5); put16(m + 6, 16); put16(m + 8, rts ? rts : 1023); m[10] = pe ? pe : 4; put16(m + 12, TWO_AC); put16(m + 20, 4); put16(m + 22, 8); if (on) m[24] = !(W.color & 0x80), m[25] = W.color & 63;
    mcu_send(K_UNI, 0x02, 0, 0, m, sizeof m, 1);
}
static int ba_tell(int t, int on, int tx, int seq, int size) {      /* first the card's own table, then the firmware */
    u8 m[8 + 40], b[8 + 12], *w = m + 20; int r; memset(m, 0, sizeof m); memset(b, 0, sizeof b);
    m[1] = b[1] = WCID_AP; m[2] = b[2] = 1; m[4] = b[4] = 1; put16(m + 8, 13); put16(m + 10, 40); m[12] = WCID_AP; m[13] = 2; m[14] = 1;
    put16(w, 8); put16(w + 2, 28); w[4] = t; w[5] = tx ? 1 : 2; if (tx) { if (on) put16(w + 8, seq); w[10] = on; } else { memcpy(w + 14, W.bssid, 6); w[20] = t; w[22] = 1; } if (on) put16(w + 12, size);
    if ((r = mcu_send(K_UNI, 0x03, 0, 0, m, sizeof m, 1))) return r;
    put16(b + 8, 6); put16(b + 10, 12); b[12] = t; b[13] = tx ? 1 : 2; b[14] = 1; b[15] = on << t; put16(b + 16, seq); put16(b + 18, size); return mcu_send(K_UNI, 0x03, 0, 0, b, sizeof b, 1);
}

/* ---- agreeing on block ack. The requests are answered from ba_tick(), since the card cannot be given orders in the middle of receiving ---- */
static struct { u8 what, dialog; int cap, seq, status; } ask[16]; static int nask, tx_ba, tx_tries; static u64 tx_at; static u32 qos_out;      /* tx_ba: 0 not yet, 1 asked, 2 in use, 3 refused */
static void ba_reset(void) { int t; for (t = 0; t < 8; t++) rb_stop(t); nask = tx_ba = tx_tries = 0; tx_at = 0; qos_out = 0; }
static void ba_frame(const u8 *f, int len) {
    if (nask == 16 || len < 28) return; ask[nask].what = f[25]; ask[nask].dialog = f[26];
    if (f[25] == 0 && len >= 33) ask[nask].cap = f[27] | f[28] << 8, ask[nask].seq = (f[31] | f[32] << 8) >> 4; else if (f[25] == 1 && len >= 33) ask[nask].status = f[27] | f[28] << 8, ask[nask].cap = f[29] | f[30] << 8; else if (f[25] == 2) ask[nask].cap = f[26] | f[27] << 8; else return; nask++;
}
static void hdr80211(u8 *f, int fc0, int fc1, const u8 *a1, const u8 *a3);
#ifndef WIFI_TEST
static int tx80211(const u8 *f, int len, int wcid, int fixed, int protect);
#endif
static void ba_tick(void) {
    static int in; if (in || in_mcu || W.state != 3) return; if (!nask && (tx_ba > 1 || tx_tries > 3)) return; in = 1;
    while (nask) {
        int w = ask[0].what, dlg = ask[0].dialog, cap = ask[0].cap, seq = ask[0].seq, st = ask[0].status, t = cap >> 2 & 15, size = cap >> 6, top = W.he ? 256 : 64; memmove(ask, ask + 1, --nask * sizeof *ask); if (!size || size > top) size = top;
        if (w == 0) { u8 r[33]; int yes = W.ht && std_now > L_OLD && t < 8 && !ba_tell(t, 1, 0, seq, size); if (yes) rb_start(t, seq, size);
            hdr80211(r, 0xd0, 0, W.bssid, W.bssid); r[24] = 3; r[25] = 1; r[26] = dlg; put16(r + 27, yes ? 0 : 37); put16(r + 29, (cap & 0x3f) | size << 6); put16(r + 31, 0); tx80211(r, 33, WCID_AP, 1, 0); wlog("block ack in, TID %d: %s, %d frames from %d\n", t, yes ? "yes" : "no", size, seq); }
        else if (w == 1) { if (tx_ba != 1) continue; if (st || ba_tell(0, 1, 1, qos_out & 0xfff, size)) tx_ba = 3, wlog("block ack out: refused (%d)\n", st); else tx_ba = 2, wlog("block ack out: %d frames\n", size); }
        else { t = cap >> 12 & 15; if (cap & 0x800) { if (t < 8 && rb[t].on) rb_stop(t), ba_tell(t, 0, 0, 0, 0); } else if (!t && tx_ba == 2) ba_tell(0, 0, 1, 0, 0), tx_ba = 3; wlog("block ack %s, TID %d: ended by the access point\n", cap & 0x800 ? "in" : "out", t); }
    }
    if (W.ht && std_now > L_OLD && tx_ba < 2 && tx_tries < 4 && qos_out > 8 && ticks_ms() - tx_at > 1000) { u8 r[33]; hdr80211(r, 0xd0, 0, W.bssid, W.bssid); r[24] = 3; r[25] = 0; r[26] = 1 + tx_tries; put16(r + 27, 1 | 2 | (W.he ? 256 : 64) << 6); put16(r + 29, 0); put16(r + 31, (qos_out & 0xfff) << 4); tx80211(r, 33, WCID_AP, 1, 0); tx_ba = 1; tx_tries++; tx_at = ticks_ms(); }
    in = 0;
}
/* the speed of the last frame that came, from the card's description of it */
static int speed(char *o, int n) {
    static const u16 per[] = { 30, 60, 90, 120, 180, 240, 270, 300, 360, 400, 450, 500 }, ax[] = { 234, 468, 980, 1960 }, ac[] = { 52, 108, 234, 468 }; u32 v = W.rate; int m = v & 127, ss = (v >> 7 & 7) + 1, w = v >> 12 & 7, gi = v >> 15 & 3, mode = v >> 24 & 15; u32 r = 0;
    *o = 0; if (!v || w > 3) return 0; if (mode == 2 || mode == 3) { ss = m / 8 + 1; m &= 7; if (w > 1) return 0; r = ac[w] * ss * per[m] / 6 / (gi ? 36 : 40) * 10; } else if (mode == 4 && m < 10) r = ac[w] * ss * per[m] / 6 / (gi ? 36 : 40) * 10; else if (mode >= 8 && mode < 12 && (m &= 15) < 12) r = ax[w] * ss * per[m] / 6 / (gi == 0 ? 136 : gi == 1 ? 144 : 160) * 10; else return 0;
    r /= 10; snprintf(o, n, "%u Mbit/s (802.11%s, %d MHz, %d stream%s, MCS %d)", r, mode >= 8 ? "ax" : mode == 4 ? "ac" : "n", 20 << w, ss, ss > 1 ? "s" : "", m); return (int)r;
}
