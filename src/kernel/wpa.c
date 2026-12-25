/* WPA2-Personal key handling: the passphrase hash, the 802.11 PRF, EAPOL MICs and AES key unwrap.
   Kept free of kernel calls so tests/host/wpa_test.c can check it against the published test vectors. */
#include "../vendor/bearssl/bearssl.h"
#include "wpa.h"

void wpa_hmac_sha1(const u8 *key, int klen, const u8 *d, int dlen, u8 out[20]) {
    br_hmac_key_context kc; br_hmac_context hc;
    br_hmac_key_init(&kc, &br_sha1_vtable, key, klen);
    br_hmac_init(&hc, &kc, 0); br_hmac_update(&hc, d, dlen); br_hmac_out(&hc, out);
}
void wpa_hmac_sha256(const u8 *key, int klen, const u8 *d, int dlen, u8 out[32]) {
    br_hmac_key_context kc; br_hmac_context hc;
    br_hmac_key_init(&kc, &br_sha256_vtable, key, klen);
    br_hmac_init(&hc, &kc, 0); br_hmac_update(&hc, d, dlen); br_hmac_out(&hc, out);
}

/* PMK = PBKDF2-HMAC-SHA1(passphrase, SSID, 4096 rounds, 32 bytes) */
void wpa_pmk(const char *pass, const u8 *ssid, int slen, u8 pmk[32]) {
    br_hmac_key_context kc; br_hmac_context hc; u8 u[20], t[20], salt[36]; int blk, i, j, plen = 0;
    while (pass[plen]) plen++;
    br_hmac_key_init(&kc, &br_sha1_vtable, pass, plen);
    for (blk = 1; blk <= 2; blk++) {
        memcpy(salt, ssid, slen); salt[slen] = 0; salt[slen + 1] = 0; salt[slen + 2] = 0; salt[slen + 3] = blk;
        br_hmac_init(&hc, &kc, 0); br_hmac_update(&hc, salt, slen + 4); br_hmac_out(&hc, u); memcpy(t, u, 20);
        for (i = 1; i < 4096; i++) { br_hmac_init(&hc, &kc, 0); br_hmac_update(&hc, u, 20); br_hmac_out(&hc, u); for (j = 0; j < 20; j++) t[j] ^= u[j]; }
        memcpy(pmk + (blk - 1) * 20, t, blk == 1 ? 20 : 12);
    }
}

/* IEEE 802.11 PRF-n (SHA-1): HMAC(K, label || 0 || data || i) for i = 0, 1, ... */
void wpa_prf(const u8 *key, int klen, const char *label, const u8 *d, int dlen, u8 *out, int olen) {
    u8 buf[200], h[20]; int ll = 0, n, i;
    while (label[ll]) ll++;
    memcpy(buf, label, ll); buf[ll] = 0; memcpy(buf + ll + 1, d, dlen); n = ll + 1 + dlen;
    for (i = 0; olen > 0; i++) { buf[n] = i; wpa_hmac_sha1(key, klen, buf, n + 1, h); memcpy(out, h, olen < 20 ? olen : 20); out += 20; olen -= 20; }
}
/* IEEE 802.11 KDF (SHA-256), for the PSK-SHA256 key management (AKM 6) */
void wpa_kdf256(const u8 *key, const char *label, const u8 *d, int dlen, u8 *out, int bits) {
    u8 buf[220], h[32]; int ll = 0, n, i, olen = bits / 8;
    while (label[ll]) ll++;
    for (i = 1; olen > 0; i++) {
        buf[0] = i; buf[1] = i >> 8; memcpy(buf + 2, label, ll); memcpy(buf + 2 + ll, d, dlen); n = 2 + ll + dlen; buf[n] = bits; buf[n + 1] = bits >> 8;
        wpa_hmac_sha256(key, 32, buf, n + 2, h); memcpy(out, h, olen < 32 ? olen : 32); out += 32; olen -= 32;
    }
}

/* ---- AES-128 (FIPS-197), small table version ---- */
static u8 sb[256], isb[256]; static int tables;
static u8 xt(u8 x) { return (u8)(x << 1 ^ (x & 0x80 ? 0x1b : 0)); }
static u8 mul(u8 a, u8 b) { u8 r = 0; while (b) { if (b & 1) r ^= a; a = xt(a); b >>= 1; } return r; }
static void make_tables(void) {
    int i; u8 p = 1, q = 1;
    do {                                                           /* walk the multiplicative group with generator 3 */
        p = p ^ xt(p); q ^= q << 1; q ^= q << 2; q ^= q << 4; if (q & 0x80) q ^= 0x09;
        { u8 x = q ^ (q << 1 | q >> 7) ^ (q << 2 | q >> 6) ^ (q << 3 | q >> 5) ^ (q << 4 | q >> 4); sb[p] = x ^ 0x63; }
    } while (p != 1);
    sb[0] = 0x63;
    for (i = 0; i < 256; i++) isb[sb[i]] = i;
    tables = 1;
}
void aes_key(Aes *a, const u8 k[16]) {
    int i; u8 rc = 1;
    if (!tables) make_tables();
    memcpy(a->rk, k, 16);
    for (i = 16; i < 176; i += 4) {
        u8 t[4]; memcpy(t, a->rk + i - 4, 4);
        if (i % 16 == 0) { u8 x = t[0]; t[0] = sb[t[1]] ^ rc; t[1] = sb[t[2]]; t[2] = sb[t[3]]; t[3] = sb[x]; rc = xt(rc); }
        a->rk[i] = a->rk[i - 16] ^ t[0]; a->rk[i + 1] = a->rk[i - 15] ^ t[1]; a->rk[i + 2] = a->rk[i - 14] ^ t[2]; a->rk[i + 3] = a->rk[i - 13] ^ t[3];
    }
}
void aes_enc(const Aes *a, u8 b[16]) {
    int r, i; u8 t[16];
    for (i = 0; i < 16; i++) b[i] ^= a->rk[i];
    for (r = 1; r <= 10; r++) {
        for (i = 0; i < 16; i++) t[i] = sb[b[(i + 4 * (i & 3)) & 15]];        /* SubBytes + ShiftRows */
        for (i = 0; i < 16; i += 4) {
            if (r < 10) { u8 a0 = t[i], a1 = t[i + 1], a2 = t[i + 2], a3 = t[i + 3], e = a0 ^ a1 ^ a2 ^ a3;
                b[i] = a0 ^ e ^ xt(a0 ^ a1); b[i + 1] = a1 ^ e ^ xt(a1 ^ a2); b[i + 2] = a2 ^ e ^ xt(a2 ^ a3); b[i + 3] = a3 ^ e ^ xt(a3 ^ a0); }
            else memcpy(b + i, t + i, 4);
        }
        for (i = 0; i < 16; i++) b[i] ^= a->rk[r * 16 + i];
    }
}
void aes_dec(const Aes *a, u8 b[16]) {
    int r, i; u8 t[16];
    for (i = 0; i < 16; i++) b[i] ^= a->rk[160 + i];
    for (r = 9; r >= 0; r--) {
        for (i = 0; i < 16; i++) t[(i + 4 * (i & 3)) & 15] = isb[b[i]];        /* inverse ShiftRows + SubBytes */
        for (i = 0; i < 16; i++) t[i] ^= a->rk[r * 16 + i];
        for (i = 0; i < 16; i += 4) {
            if (r > 0) { u8 a0 = t[i], a1 = t[i + 1], a2 = t[i + 2], a3 = t[i + 3];
                b[i] = mul(a0, 14) ^ mul(a1, 11) ^ mul(a2, 13) ^ mul(a3, 9); b[i + 1] = mul(a0, 9) ^ mul(a1, 14) ^ mul(a2, 11) ^ mul(a3, 13);
                b[i + 2] = mul(a0, 13) ^ mul(a1, 9) ^ mul(a2, 14) ^ mul(a3, 11); b[i + 3] = mul(a0, 11) ^ mul(a1, 13) ^ mul(a2, 9) ^ mul(a3, 14); }
            else memcpy(b + i, t + i, 4);
        }
    }
}

/* RFC 3394 key unwrap: n 64-bit blocks of output from n+1 input blocks; 0 when the check value is right */
int aes_unwrap(const u8 kek[16], const u8 *in, int inlen, u8 *out) {
    Aes a; u8 A[8], B[16]; int n = inlen / 8 - 1, i, j, k;
    if (n < 1 || inlen % 8) return -1;
    aes_key(&a, kek); memcpy(A, in, 8); memcpy(out, in + 8, n * 8);
    for (j = 5; j >= 0; j--) for (i = n; i >= 1; i--) {
        unsigned t = n * j + i;
        memcpy(B, A, 8); for (k = 7; k >= 4; k--, t >>= 8) B[k] ^= t & 0xff;
        memcpy(B + 8, out + (i - 1) * 8, 8); aes_dec(&a, B); memcpy(A, B, 8); memcpy(out + (i - 1) * 8, B + 8, 8);
    }
    for (i = 0; i < 8; i++) if (A[i] != 0xa6) return -1;
    return 0;
}
/* AES-128-CMAC (RFC 4493), the EAPOL MIC for key descriptor version 3 */
void aes_cmac(const u8 key[16], const u8 *m, int len, u8 out[16]) {
    Aes a; u8 L[16] = {0}, K1[16], K2[16], X[16] = {0}, last[16]; int n = (len + 15) / 16, i, j, full;
    aes_key(&a, key); aes_enc(&a, L);
    for (i = 0; i < 16; i++) K1[i] = L[i] << 1 | (i < 15 ? L[i + 1] >> 7 : 0); if (L[0] & 0x80) K1[15] ^= 0x87;
    for (i = 0; i < 16; i++) K2[i] = K1[i] << 1 | (i < 15 ? K1[i + 1] >> 7 : 0); if (K1[0] & 0x80) K2[15] ^= 0x87;
    if (!n) n = 1;
    full = len && len % 16 == 0;
    for (i = 0; i < 16; i++) { int p = (n - 1) * 16 + i; last[i] = p < len ? m[p] : p == len ? 0x80 : 0; last[i] ^= full ? K1[i] : K2[i]; }
    for (i = 0; i < n - 1; i++) { for (j = 0; j < 16; j++) X[j] ^= m[i * 16 + j]; aes_enc(&a, X); }
    for (j = 0; j < 16; j++) X[j] ^= last[j];
    aes_enc(&a, X); memcpy(out, X, 16);
}

/* ---- the station side of the 4-way handshake and group key updates (IEEE 802.11-2020 12.7.6) ---- */
static void eapol_mic(Wpa *k, u8 *e, int len) {
    u8 h[32]; memset(e + 81, 0, 16);
    if (k->ver == 3) aes_cmac(k->ptk, e, len, e + 81); else { wpa_hmac_sha1(k->ptk, 16, e, len, h); memcpy(e + 81, h, 16); }
}
static int eapol_mic_ok(Wpa *k, const u8 *e, int len) {
    static u8 c[600]; u8 want[16];
    if (len > (int)sizeof c) return 0;
    memcpy(c, e, len); memcpy(want, e + 81, 16); eapol_mic(k, c, len);
    return !memcmp(c + 81, want, 16);
}
static void derive_ptk(Wpa *k) {
    u8 d[76];
    if (memcmp(k->aa, k->spa, 6) < 0) { memcpy(d, k->aa, 6); memcpy(d + 6, k->spa, 6); } else { memcpy(d, k->spa, 6); memcpy(d + 6, k->aa, 6); }
    if (memcmp(k->anonce, k->snonce, 32) < 0) { memcpy(d + 12, k->anonce, 32); memcpy(d + 44, k->snonce, 32); } else { memcpy(d + 12, k->snonce, 32); memcpy(d + 44, k->anonce, 32); }
    if (k->akm == 6) wpa_kdf256(k->pmk, "Pairwise key expansion", d, 76, k->ptk, 384);
    else wpa_prf(k->pmk, 32, "Pairwise key expansion", d, 76, k->ptk, 48);
}
static int find_gtk(Wpa *k, const u8 *kd, int len) {
    const u8 *p = kd, *e = kd + len;
    while (p + 2 <= e) {
        if (p[0] == 0xdd && p[1] >= 6 && p + 2 + p[1] <= e && p[2] == 0 && p[3] == 0x0f && p[4] == 0xac && p[5] == 1) {
            k->gtk_id = p[6] & 3; k->gtk_len = p[1] - 6; if (k->gtk_len > 32) k->gtk_len = 32; memcpy(k->gtk, p + 8, k->gtk_len); return 1;
        }
        if (p[0] == 0xdd && p[1] == 0) break;                         /* padding */
        p += 2 + p[1];
    }
    return 0;
}
static void reply(Wpa *k, const u8 *e, int info, const u8 *data, int dlen, u8 *out, int *olen) {
    memset(out, 0, 99 + dlen); out[0] = 1; out[1] = 3; out[2] = (95 + dlen) >> 8; out[3] = (95 + dlen) & 0xff; out[4] = 2;
    out[5] = (info | k->ver) >> 8; out[6] = (info | k->ver) & 0xff;
    memcpy(out + 9, e + 9, 8);
    if (info & 0x08 && !(info & 0x200)) memcpy(out + 17, k->snonce, 32);
    out[97] = dlen >> 8; out[98] = dlen & 0xff; if (dlen) memcpy(out + 99, data, dlen);
    eapol_mic(k, out, 99 + dlen); *olen = 99 + dlen;
}
#define MSG(...) snprintf(msg, mn, __VA_ARGS__)
int wpa_rx(Wpa *k, const u8 *e, int len, const u8 rnd[32], u8 *out, int *olen, char *msg, int mn) {
    int info, kdlen; static u8 plain[600];
    *olen = 0; msg[0] = 0;
    if (len < 99 || e[1] != 3 || e[4] != 2) { MSG("handshake: not an RSN key frame"); return 0; }
    info = e[5] << 8 | e[6]; kdlen = e[97] << 8 | e[98];
    if (99 + kdlen > len) { MSG("handshake: frame too short"); return 0; }
    k->ver = info & 7;
    if (k->ver != 2 && k->ver != 3) { MSG("handshake: key descriptor version %d is not supported", k->ver); return 0; }
    if ((info & 0x08) && (info & 0x80) && !(info & 0x100)) {           /* message 1 of 4 */
        memcpy(k->anonce, e + 17, 32); memcpy(k->snonce, rnd, 32); derive_ptk(k);
        reply(k, e, 0x0108, k->ie, k->ie_len, out, olen);
        MSG("handshake 1/4 received, 2/4 sent (key version %d)", k->ver);
        return 3;
    }
    if (!(info & 0x100)) return 0;
    if (!eapol_mic_ok(k, e, len)) { MSG("handshake: MIC check failed (wrong password?)"); k->bad_mic = 1; return 0; }
    if (k->have_replay && memcmp(e + 9, k->replay, 8) <= 0) { MSG("handshake: old replay counter, ignored"); return 0; }
    memcpy(k->replay, e + 9, 8); k->have_replay = 1;
    if (info & 0x1000) {
        if (kdlen < 24 || kdlen % 8 || kdlen > (int)sizeof plain + 8 || aes_unwrap(k->ptk + 16, e + 99, kdlen, plain)) { MSG("handshake: key data does not unwrap"); return 0; }
        kdlen -= 8;
    } else memcpy(plain, e + 99, kdlen);
    if ((info & 0x08) && (info & 0x40)) {                              /* message 3 of 4 */
        if (memcmp(k->anonce, e + 17, 32)) { MSG("handshake 3/4: nonce differs from 1/4"); return 0; }
        if (!find_gtk(k, plain, kdlen)) MSG("handshake 3/4: no group key in it");
        reply(k, e, 0x0308, 0, 0, out, olen);
        if (!msg[0]) MSG("handshake 3/4 received, 4/4 sent, group key %d (%d bytes)", k->gtk_id, k->gtk_len);
        k->done = 1; return 1;
    }
    if (!(info & 0x08) && (info & 0x80)) {                             /* group key update, 1 of 2 */
        if (!find_gtk(k, plain, kdlen)) { MSG("group key update without a key"); return 0; }
        reply(k, e, 0x0300, 0, 0, out, olen);
        MSG("group key update: key %d", k->gtk_id);
        return 2;
    }
    return 0;
}
