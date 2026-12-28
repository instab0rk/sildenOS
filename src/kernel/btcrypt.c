/* The sums behind pairing with a Bluetooth Low Energy device (Bluetooth Core 5.4, volume 3, part H, 2.2): the older way (c1, s1) and the newer one with a key exchange on the curve P-256
 * (f4, f5, f6, g2). Everything goes in and comes out the way it travels: the lowest byte first. AES and the curve are BearSSL's. Test with the examples of the standard: tests/host/btcrypt_test.c */
#ifndef BT_TEST
#include "kernel.h"
#include "../vendor/bearssl/bearssl.h"
#endif
static void turn(u8 *o, const u8 *p, int n) { int i; u8 t[64]; for (i = 0; i < n; i++) t[i] = p[n - 1 - i]; memcpy(o, t, n); }
static void aes_msb(const u8 *k, const u8 *in, u8 *out) { br_aes_ct64_ctr_keys c; u8 z[16]; br_aes_ct64_ctr_init(&c, k, 16); memset(z, 0, 16); br_aes_ct64_ctr_run(&c, in, (u32)in[12] << 24 | in[13] << 16 | in[14] << 8 | in[15], z, 16); memcpy(out, z, 16); }
void bt_e(const u8 *k, const u8 *in, u8 *out) { u8 a[16], b[16]; turn(a, k, 16); turn(b, in, 16); aes_msb(a, b, b); turn(out, b, 16); }
static void cmac(const u8 *k, const u8 *m, int n, u8 *out) {                     /* RFC 4493; k, m and out: the highest byte first */
    u8 l[16], x[16]; int i, j, c, full = n && !(n & 15), blocks = n ? (n + 15) / 16 : 1; memset(l, 0, 16); aes_msb(k, l, l);
    for (j = 0; j < (full ? 1 : 2); j++) { c = l[0] >> 7; for (i = 0; i < 16; i++) l[i] = (u8)(l[i] << 1 | (i < 15 ? l[i + 1] >> 7 : 0)); if (c) l[15] ^= 0x87; }
    memset(x, 0, 16); for (j = 0; j < blocks; j++) { for (i = 0; i < 16; i++) { int at = j * 16 + i; x[i] ^= at < n ? m[at] : at == n ? 0x80 : 0; if (j == blocks - 1) x[i] ^= l[i]; } aes_msb(k, x, x); } memcpy(out, x, 16);
}
void bt_c1(const u8 *k, const u8 *r, const u8 *preq, const u8 *pres, int iat, const u8 *ia, int rat, const u8 *ra, u8 *out) {
    u8 p[16], q[16]; int i; p[0] = (u8)iat; p[1] = (u8)rat; memcpy(p + 2, preq, 7); memcpy(p + 9, pres, 7); for (i = 0; i < 16; i++) p[i] ^= r[i]; bt_e(k, p, p); memcpy(q, ra, 6); memcpy(q + 6, ia, 6); memset(q + 12, 0, 4); for (i = 0; i < 16; i++) p[i] ^= q[i]; bt_e(k, p, out);
}
void bt_s1(const u8 *k, const u8 *r1, const u8 *r2, u8 *out) { u8 r[16]; memcpy(r, r2, 8); memcpy(r + 8, r1, 8); bt_e(k, r, out); }
void bt_f4(const u8 *u, const u8 *v, const u8 *x, int z, u8 *out) { u8 m[65], k[16]; turn(m, u, 32); turn(m + 32, v, 32); m[64] = (u8)z; turn(k, x, 16); cmac(k, m, 65, k); turn(out, k, 16); }
void bt_f5(const u8 *w, const u8 *n1, const u8 *n2, const u8 *a1, const u8 *a2, u8 *mac, u8 *ltk) {      /* a1, a2: six bytes of the address, then its kind */
    static const u8 salt[16] = { 0x6C, 0x88, 0x83, 0x91, 0xAA, 0xF5, 0xA5, 0x38, 0x60, 0x37, 0x0B, 0xDB, 0x5A, 0x60, 0x83, 0xBE }; u8 t[16], m[53], k[32];
    turn(k, w, 32); cmac(salt, k, 32, t); m[0] = 0; memcpy(m + 1, "btle", 4); turn(m + 5, n1, 16); turn(m + 21, n2, 16); turn(m + 37, a1, 7); turn(m + 44, a2, 7); m[51] = 1; m[52] = 0; cmac(t, m, 53, k); turn(mac, k, 16); m[0] = 1; cmac(t, m, 53, k); turn(ltk, k, 16);
}
void bt_f6(const u8 *w, const u8 *n1, const u8 *n2, const u8 *r, const u8 *io, const u8 *a1, const u8 *a2, u8 *out) {
    u8 m[65], k[16]; turn(m, n1, 16); turn(m + 16, n2, 16); turn(m + 32, r, 16); turn(m + 48, io, 3); turn(m + 51, a1, 7); turn(m + 58, a2, 7); turn(k, w, 16); cmac(k, m, 65, k); turn(out, k, 16);
}
u32 bt_g2(const u8 *u, const u8 *v, const u8 *x, const u8 *y) { u8 m[80], k[16]; turn(m, u, 32); turn(m + 32, v, 32); turn(m + 64, y, 16); turn(k, x, 16); cmac(k, m, 80, k); return ((u32)k[12] << 24 | k[13] << 16 | k[14] << 8 | k[15]) % 1000000; }
/* is this changing address one that belongs to the key irk? (ah, 2.2.2) */
int bt_mine(const u8 *irk, const u8 *a) { u8 r[16]; if (a[5] >> 6 != 1) return 0; memset(r, 0, 16); memcpy(r, a + 3, 3); bt_e(irk, r, r); return !memcmp(r, a, 3); }
/* P-256: a public key for the secret d (32 bytes; 0: this one will not do), and what both sides then know alone. A point that is not on the curve is refused */
int bt_public(const u8 *d, u8 *pub) { u8 k[32], g[65]; int i, z = 0; turn(k, d, 32); for (i = 0; i < 32; i++) z |= k[i]; if (!z || (k[0] == 0xFF && k[1] == 0xFF && k[2] == 0xFF && k[3] == 0xFF)) return 0; if (br_ec_p256_m31.mulgen(g, k, 32, 23) != 65) return 0; turn(pub, g + 1, 32); turn(pub + 32, g + 33, 32); return 1; }
int bt_shared(const u8 *d, const u8 *pub, u8 *out) { u8 k[32], g[65]; turn(k, d, 32); g[0] = 4; turn(g + 1, pub, 32); turn(g + 33, pub + 32, 32); if (!br_ec_p256_m31.mul(g, 65, k, 32, 23)) return 0; turn(out, g + 1, 32); return 1; }
