/* WPA2-Personal crypto and handshake used by the Wi-Fi driver (wpa.c) */
#ifndef WPA_H
#define WPA_H
#ifdef WPA_HOST_TEST
#include <stdint.h>
#include <string.h>
#include <stdio.h>
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef uint64_t u64;
#else
#include "silden.h"
#endif
typedef struct { u8 rk[176]; } Aes;
void aes_key(Aes *a, const u8 k[16]);
void aes_enc(const Aes *a, u8 b[16]);
void aes_dec(const Aes *a, u8 b[16]);
int  aes_unwrap(const u8 kek[16], const u8 *in, int inlen, u8 *out);
void aes_cmac(const u8 key[16], const u8 *m, int len, u8 out[16]);
void wpa_hmac_sha1(const u8 *key, int klen, const u8 *d, int dlen, u8 out[20]);
void wpa_hmac_sha256(const u8 *key, int klen, const u8 *d, int dlen, u8 out[32]);
void wpa_pmk(const char *pass, const u8 *ssid, int slen, u8 pmk[32]);
void wpa_prf(const u8 *key, int klen, const char *label, const u8 *d, int dlen, u8 *out, int olen);
void wpa_kdf256(const u8 *key, const char *label, const u8 *d, int dlen, u8 *out, int bits);

typedef struct {
    u8 pmk[32], aa[6], spa[6], anonce[32], snonce[32], ptk[48], replay[8], gtk[32], ie[40];
    int ie_len, akm, ver, gtk_len, gtk_id, have_replay, done, bad_mic;
} Wpa;
/* an EAPOL-Key frame from the access point (from the 802.1X header on); a reply may be put in out.
   0 nothing to do, 1 handshake done: install PTK (k->ptk + 32) and GTK, 2 new GTK, 3 reply only */
int wpa_rx(Wpa *k, const u8 *e, int len, const u8 rnd[32], u8 *out, int *olen, char *msg, int mn);
#endif
