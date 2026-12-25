/* TLS 1.3 (RFC 8446), client side, built from BearSSL's building blocks (BearSSL itself stops at TLS 1.2).
 *
 * Key exchange X25519, P-256 or P-384 (with HelloRetryRequest), ciphers AES-128-GCM, AES-256-GCM and
 * ChaCha20-Poly1305, server signatures ECDSA (P-256, P-384, P-521) and RSA-PSS. Certificates are checked by BearSSL's
 * X.509 code against the Mozilla roots, exactly as for TLS 1.2. No session resumption, no 0-RTT, no client
 * certificates (an empty one is sent if asked). tls.c uses this first and falls back to BearSSL's TLS 1.2 when the
 * server does not speak TLS 1.3.
 */
#include "../vendor/bearssl/bearssl.h"
#ifdef T13_TEST
#include <strings.h>
#define stricmp strcasecmp
#define fib_offload(f, a) f(a)
#else
#include "net.h"
#include "fiber.h"
#endif
void random_bytes(void *p, int n);
int tls_x509_prepare(br_x509_minimal_context *xc, char *why, int n);    /* tls.c: trust anchors, hashes, clock */

enum { HS_CH = 1, HS_SH = 2, HS_NST = 4, HS_EE = 8, HS_CERT = 11, HS_CREQ = 13, HS_CV = 15, HS_FIN = 20, HS_KU = 24, HS_MHASH = 254 };
typedef struct { int on, chacha, klen; u8 key[32], iv[12], h[16]; u64 seq; br_aes_ct64_ctr_keys aes; } Dir;
typedef struct T13 {
    Tcp *t; int ms;
    u16 suite; const br_hash_class *hc; int hlen;
    u8 *tr; int trn, trcap;                                      /* the handshake so far, for the transcript hash */
    u8 ib[16384 + 256 + 5]; int ibn;                             /* bytes from the network, not yet a whole record */
    u8 rec[16384 + 256]; int recn, recpos, rectype;              /* the last record, decrypted */
    u8 *hs; int hsn, hscap, hsused;                              /* handshake bytes waiting to be read; the last message's size */
    Dir rd, wr;
    u8 s_ap[48], c_ap[48];
    int closed;
} T13;

/* ---------------------------------------------------------------- small helpers */
typedef struct { u8 *p; int n, cap; } Buf;
static void bput(Buf *b, const void *d, int n) { if (b->n + n > b->cap) b->p = realloc(b->p, b->cap = (b->n + n) * 2 + 256); memcpy(b->p + b->n, d, n); b->n += n; }
static void b8(Buf *b, int v) { u8 x = v; bput(b, &x, 1); }
static void b16(Buf *b, int v) { u8 x[2] = { v >> 8, v }; bput(b, x, 2); }
static int bopen(Buf *b, int bytes) { int at = b->n; u8 z[3] = { 0 }; bput(b, z, bytes); return at; }     /* a length to fill in later */
static void bclose(Buf *b, int at, int bytes) { int l = b->n - at - bytes, i; for (i = 0; i < bytes; i++) b->p[at + i] = l >> (8 * (bytes - 1 - i)); }
static int g16(const u8 *p) { return p[0] << 8 | p[1]; }
static int g24(const u8 *p) { return p[0] << 16 | p[1] << 8 | p[2]; }
static void fail(char *why, int n, const char *f, const char *x) { if (!why[0]) snprintf(why, n, f, x); }

static void hash_of(const br_hash_class *hc, const void *d, int n, u8 *out) { br_hash_compat_context c; hc->init(&c.vtable); hc->update(&c.vtable, d, n); hc->out(&c.vtable, out); }
static void hmac(const br_hash_class *hc, const u8 *k, int kl, const u8 *d, int dl, u8 *out) {
    br_hmac_key_context kc; br_hmac_context c; br_hmac_key_init(&kc, hc, k, kl); br_hmac_init(&c, &kc, 0); br_hmac_update(&c, d, dl); br_hmac_out(&c, out);
}
/* HKDF-Expand-Label for outputs up to one hash long, which is all TLS 1.3 needs here */
static void expand_label(T13 *s, const u8 *secret, const char *label, const u8 *ctx, int cl, u8 *out, int ol) {
    u8 info[2 + 1 + 6 + 32 + 1 + 64 + 1], m[64]; int n = 0, ll = strlen(label);
    info[n++] = ol >> 8; info[n++] = ol; info[n++] = 6 + ll; memcpy(info + n, "tls13 ", 6); n += 6; memcpy(info + n, label, ll); n += ll;
    info[n++] = cl; memcpy(info + n, ctx, cl); n += cl; info[n++] = 1;
    hmac(s->hc, secret, s->hlen, info, n, m); memcpy(out, m, ol);
}
static void transcript(T13 *s, u8 *out) { hash_of(s->hc, s->tr, s->trn, out); }
static void derive(T13 *s, const u8 *secret, const char *label, const u8 *th, u8 *out) { expand_label(s, secret, label, th, s->hlen, out, s->hlen); }
static void add_tr(T13 *s, const u8 *m, int n) { if (s->trn + n > s->trcap) s->tr = realloc(s->tr, s->trcap = (s->trn + n) * 2 + 4096); memcpy(s->tr + s->trn, m, n); s->trn += n; }

/* ---------------------------------------------------------------- record protection */
static void dir_set(T13 *s, Dir *d, const u8 *secret) {
    u8 z[12] = { 0 };
    d->chacha = s->suite == 0x1303; d->klen = s->suite == 0x1301 ? 16 : 32;
    expand_label(s, secret, "key", 0, 0, d->key, d->klen); expand_label(s, secret, "iv", 0, 0, d->iv, 12);
    if (!d->chacha) { br_aes_ct64_ctr_vtable.init(&d->aes.vtable, d->key, d->klen); memset(d->h, 0, 16); d->aes.vtable->run(&d->aes.vtable, z, 0, d->h, 16); }
    d->seq = 0; d->on = 1;
}
static void nonce(Dir *d, u8 *n) { int i; memcpy(n, d->iv, 12); for (i = 0; i < 8; i++) n[4 + i] ^= (u8)(d->seq >> (56 - 8 * i)); }
static void gcm_tag(Dir *d, const u8 *aad, const u8 *ct, int len, const u8 *n, u8 *tag) {
    u8 lens[16], j0[12]; int i;
    for (i = 0; i < 8; i++) { lens[i] = (u8)((u64)5 * 8 >> (56 - 8 * i)); lens[8 + i] = (u8)((u64)len * 8 >> (56 - 8 * i)); }
    memset(tag, 0, 16); br_ghash_ctmul64(tag, d->h, aad, 5); br_ghash_ctmul64(tag, d->h, ct, len); br_ghash_ctmul64(tag, d->h, lens, 16);
    memcpy(j0, n, 12); d->aes.vtable->run(&d->aes.vtable, j0, 1, tag, 16);
}
static void seal(Dir *d, const u8 *aad, u8 *data, int len, u8 *tag) {
    u8 n[12]; nonce(d, n);
    if (d->chacha) br_poly1305_ctmul_run(d->key, n, data, len, aad, 5, tag, br_chacha20_ct_run, 1);
    else { d->aes.vtable->run(&d->aes.vtable, n, 2, data, len); gcm_tag(d, aad, data, len, n, tag); }
    d->seq++;
}
static int open_(Dir *d, const u8 *aad, u8 *data, int len, const u8 *tag) {
    u8 n[12], t[16]; int i, bad = 0; nonce(d, n);
    if (d->chacha) br_poly1305_ctmul_run(d->key, n, data, len, aad, 5, t, br_chacha20_ct_run, 0);
    else { gcm_tag(d, aad, data, len, n, t); }
    for (i = 0; i < 16; i++) bad |= t[i] ^ tag[i];
    if (bad) return 0;
    if (!d->chacha) d->aes.vtable->run(&d->aes.vtable, n, 2, data, len);
    d->seq++; return 1;
}

/* ---------------------------------------------------------------- records */
static int send_all(T13 *s, const u8 *p, int n) { return tcp_send(s->t, p, n) > 0; }
static int rec_send(T13 *s, int type, const u8 *d, int n) {
    while (n > 0 || type == 21) {
        int k = n > 16384 ? 16384 : n, l; u8 *o = malloc(5 + k + 1 + 16);
        o[0] = s->wr.on ? 23 : type; o[1] = 3; o[2] = 3;
        memcpy(o + 5, d, k); l = k;
        if (s->wr.on) { o[5 + l++] = type; l += 16; o[3] = l >> 8; o[4] = l; seal(&s->wr, o, o + 5, l - 16, o + 5 + l - 16); }
        else { o[3] = l >> 8; o[4] = l; }
        l = send_all(s, o, 5 + l); free(o);
        if (!l) return 0;
        d += k; n -= k; if (type == 21) break;
    }
    return 1;
}
/* the next record into s->rec; 0 on a network problem, -1 on a broken record */
static int rec_recv(T13 *s, char *why, int wn) {
    int len, r;
    for (;;) {
        if (s->ibn >= 5) {
            len = g16(s->ib + 3);
            if (len > 16384 + 256) { fail(why, wn, "%s", "the site sent a record that is too large"); return -1; }
            if (s->ibn >= 5 + len) break;
        }
        r = tcp_recv(s->t, s->ib + s->ibn, sizeof s->ib - s->ibn, s->ms);
        if (r <= 0) { s->closed = 1; return 0; }
        s->ibn += r;
    }
    s->rectype = s->ib[0];
    if (s->rectype == 23 && s->rd.on) {
        int n = len - 16;
        if (n < 1) { fail(why, wn, "%s", "the site sent a broken record"); return -1; }
        memcpy(s->rec, s->ib + 5, n);
        if (!open_(&s->rd, s->ib, s->rec, n, s->ib + 5 + n)) { fail(why, wn, "%s", "a record from the site did not check out (decryption failed)"); return -1; }
        while (n > 0 && !s->rec[n - 1]) n--;                      /* padding, then the real type */
        if (!n) { fail(why, wn, "%s", "the site sent an empty record"); return -1; }
        s->rectype = s->rec[--n]; s->recn = n;
    } else { memcpy(s->rec, s->ib + 5, len); s->recn = len; }
    memmove(s->ib, s->ib + 5 + len, s->ibn - 5 - len); s->ibn -= 5 + len; s->recpos = 0;
    return 1;
}
static const char *alert_name(int a) {
    switch (a) { case 40: return "handshake failure"; case 42: case 43: case 44: case 45: case 46: return "certificate problem"; case 47: return "illegal parameter";
        case 48: return "unknown certificate issuer"; case 50: return "decode error"; case 51: return "decrypt error"; case 70: return "protocol version"; case 71: return "insufficient security";
        case 80: return "internal error"; case 109: return "missing extension"; case 110: return "unsupported extension"; case 112: return "unrecognised name"; case 120: return "no application protocol"; }
    return "error";
}
/* the next handshake message: its type, body and length (valid until the next call); 0 / -1 as rec_recv, -2 alert */
static int hs_next(T13 *s, int *type, u8 **body, int *len, char *why, int wn, int *alert) {
    if (s->hsused) { memmove(s->hs, s->hs + s->hsused, s->hsn - s->hsused); s->hsn -= s->hsused; s->hsused = 0; }
    for (;;) {
        if (s->hsn >= 4 && s->hsn >= 4 + g24(s->hs + 1)) break;
        { int r = rec_recv(s, why, wn); if (r <= 0) return r; }
        if (s->rectype == 20) continue;                            /* "change cipher spec" for old middleboxes: ignore */
        if (s->rectype == 21) { *alert = s->recn >= 2 ? s->rec[1] : 0; return -2; }
        if (s->rectype != 22) { fail(why, wn, "%s", "the site sent data in the middle of the handshake"); return -1; }
        if (s->hsn + s->recn > s->hscap) s->hs = realloc(s->hs, s->hscap = (s->hsn + s->recn) * 2 + 4096);
        memcpy(s->hs + s->hsn, s->rec, s->recn); s->hsn += s->recn;
    }
    *type = s->hs[0]; *len = g24(s->hs + 1); *body = s->hs + 4; s->hsused = 4 + *len;
    return 1;
}

/* ---------------------------------------------------------------- RSA-PSS (RFC 8017 9.1.2), salt as long as the hash */
static int pss_ok(const br_rsa_public_key *pk, const br_hash_class *hc, int hl, const u8 *mh, const u8 *sig, int sl) {
    u8 em[1024], db[1024], mp[8 + 64 + 64], h2[64], c4[4]; int nl = pk->nlen, bits, i, emlen, dblen, k, ok = 1; const u8 *n = pk->n;
    while (nl && !*n) n++, nl--;
    if (sl != nl || nl > (int)sizeof em || nl < hl * 2 + 2) return 0;
    for (bits = nl * 8; bits && !(n[0] >> ((bits - 1) & 7) & 1); bits--);   /* bits of the modulus */
    memcpy(em, sig, sl);
    { br_rsa_public_key k2 = *pk; k2.n = (unsigned char *)n; k2.nlen = nl; if (!br_rsa_i31_public(em, nl, &k2)) return 0; }
    emlen = (bits - 1 + 7) / 8; { u8 *e = em + (nl - emlen);
      if (nl > emlen && em[0]) return 0;
      if (e[emlen - 1] != 0xbc) return 0;
      dblen = emlen - hl - 1;
      for (k = 0, i = 0; i < dblen; k++) {                          /* MGF1 */
          u8 t[64]; br_hash_compat_context c; c4[0] = k >> 24; c4[1] = k >> 16; c4[2] = k >> 8; c4[3] = k;
          hc->init(&c.vtable); hc->update(&c.vtable, e + dblen, hl); hc->update(&c.vtable, c4, 4); hc->out(&c.vtable, t);
          for (int j = 0; j < hl && i < dblen; j++, i++) db[i] = e[i] ^ t[j];
      }
      db[0] &= 0xff >> (8 * emlen - (bits - 1));
      for (i = 0; i < dblen - hl - 1; i++) if (db[i]) ok = 0;
      if (db[dblen - hl - 1] != 1) ok = 0;
      memset(mp, 0, 8); memcpy(mp + 8, mh, hl); memcpy(mp + 8 + hl, db + dblen - hl, hl);
      hash_of(hc, mp, 8 + 2 * hl, h2);
      for (i = 0; i < hl; i++) if (h2[i] != e[dblen + i]) ok = 0; }
    return ok;
}

/* ---------------------------------------------------------------- the handshake */
static const u8 hrr_random[32] = { 0xCF,0x21,0xAD,0x74,0xE5,0x9A,0x61,0x11,0xBE,0x1D,0x8C,0x02,0x1E,0x65,0xB8,0x91,0xC2,0xA2,0x11,0x16,0x7A,0xBB,0x8C,0x5E,0x07,0x9E,0x09,0xE2,0xC8,0xA8,0x33,0x9C };
typedef struct { int group; u8 priv[48]; int privlen; u8 pub[97]; int publen; } Share;
static int mulgen_(void *a) { Share *k = a; const br_ec_impl *ec = &br_ec_all_m31; int curve = k->group == 0x1d ? BR_EC_curve25519 : k->group == 0x17 ? BR_EC_secp256r1 : BR_EC_secp384r1; k->publen = (int)ec->mulgen(k->pub, k->priv, k->privlen, curve); return 0; }
static void make_share(Share *k, int group) {
    k->group = group; k->privlen = group == 0x18 ? 48 : 32;
    random_bytes(k->priv, k->privlen);
    if (group != 0x1d) { k->priv[0] &= 0x7f; k->priv[k->privlen - 1] |= 1; }      /* below the group order, not zero */
    fib_offload(mulgen_, k);
}
static int shared_secret(const Share *k, const u8 *peer, int pl, u8 *out, int *ol) {
    const br_ec_impl *ec = &br_ec_all_m31; u8 p[133]; size_t xl, xo; int curve = k->group == 0x1d ? BR_EC_curve25519 : k->group == 0x17 ? BR_EC_secp256r1 : BR_EC_secp384r1, i, z = 0;
    if (pl != k->publen || pl > (int)sizeof p) return 0;
    memcpy(p, peer, pl);
    if (!ec->mul(p, pl, k->priv, k->privlen, curve)) return 0;
    xo = ec->xoff(curve, &xl); memcpy(out, p + xo, xl); *ol = (int)xl;
    for (i = 0; i < (int)xl; i++) z |= out[i];
    return z != 0;                                                    /* all zeros: a bad point (X25519) */
}
typedef struct { const Share *k; const u8 *peer; int pl; u8 *out; int *ol; } Sec; static int secret_(void *a) { Sec *q = a; return shared_secret(q->k, q->peer, q->pl, q->out, q->ol); }
/* checking a chain of certificates takes the longest: on another core, and once per site and certificate */
typedef struct { br_x509_minimal_context *xc; const char *host; const u8 *q, *qe; int none; } Chain;
static int chain_(void *a) {
    Chain *c = a; const br_x509_class **xv = &c->xc->vtable; const u8 *q = c->q, *qe = c->qe; int first = 1; (*xv)->start_chain(xv, c->host); if (q < qe) q += 1 + q[0]; q += 3;
    while (q + 3 <= qe) { int cl = g24(q); q += 3; if (q + cl > qe) break; (*xv)->start_cert(xv, cl); (*xv)->append(xv, q, cl); (*xv)->end_cert(xv); q += cl; if (q + 2 > qe) break; q += 2 + g16(q); first = 0; }
    c->none = first; return first ? 0 : (int)(*xv)->end_chain(xv);
}
static struct { u8 h[32]; char host[100]; br_x509_pkey pk; u8 key[1024]; } known[24]; static int nknown;
typedef struct { const br_x509_pkey *pk; const br_hash_class *sh; int alg, shl, sl; const u8 *h, *sig; } Sig;
static int sig_(void *a) { Sig *q = a; if ((q->alg & 0xff) == 3 && q->pk->key_type == BR_KEYTYPE_EC) return br_ecdsa_i31_vrfy_asn1(&br_ec_all_m31, q->h, q->shl, &q->pk->key.ec, q->sig, q->sl); if ((q->alg >> 8) == 8 && q->pk->key_type == BR_KEYTYPE_RSA) return pss_ok(&q->pk->key.rsa, q->sh, q->shl, q->h, q->sig, q->sl); return 0; }
static void client_hello(Buf *b, const char *host, const u8 *random, const u8 *sid, Share *ks, int nks, const u8 *cookie, int cookielen) {
    int m, e, x, y, i, hl = strlen(host);
    b->n = 0;
    b8(b, HS_CH); m = bopen(b, 3);
    b16(b, 0x0303); bput(b, random, 32); b8(b, 32); bput(b, sid, 32);
    b16(b, 6); b16(b, 0x1301); b16(b, 0x1303); b16(b, 0x1302);
    b8(b, 1); b8(b, 0);
    e = bopen(b, 2);
    if (hl && !(host[0] >= '0' && host[0] <= '9')) {                 /* server name (not for numeric addresses) */
        b16(b, 0); x = bopen(b, 2); y = bopen(b, 2); b8(b, 0); b16(b, hl); bput(b, host, hl); bclose(b, y, 2); bclose(b, x, 2);
    }
    b16(b, 10); x = bopen(b, 2); b16(b, 6); b16(b, 0x1d); b16(b, 0x17); b16(b, 0x18); bclose(b, x, 2);                     /* groups */
    b16(b, 13); x = bopen(b, 2); y = bopen(b, 2);                                                                          /* signatures */
    { static const u16 sa[] = { 0x0403, 0x0804, 0x0503, 0x0805, 0x0806, 0x0603, 0x0401, 0x0501, 0x0601 }; for (i = 0; i < 9; i++) b16(b, sa[i]); }
    bclose(b, y, 2); bclose(b, x, 2);
    b16(b, 16); x = bopen(b, 2); y = bopen(b, 2); b8(b, 8); bput(b, "http/1.1", 8); bclose(b, y, 2); bclose(b, x, 2);    /* ALPN */
    b16(b, 43); b16(b, 3); b8(b, 2); b16(b, 0x0304);                                                                       /* TLS 1.3 */
    b16(b, 45); b16(b, 2); b8(b, 1); b8(b, 1);                                                                             /* psk_dhe_ke */
    if (cookie) { b16(b, 44); b16(b, cookielen); bput(b, cookie, cookielen); }
    b16(b, 51); x = bopen(b, 2); y = bopen(b, 2);                                                                          /* key shares */
    for (i = 0; i < nks; i++) { b16(b, ks[i].group); b16(b, ks[i].publen); bput(b, ks[i].pub, ks[i].publen); }
    bclose(b, y, 2); bclose(b, x, 2);
    bclose(b, e, 2); bclose(b, m, 3);
}

/* 1: connected. 0: failed (why). 2: the server does not do TLS 1.3, or refused this handshake before choosing it */
int t13_open(T13 **out, Tcp *t, const char *host, char *why, int wn) {
    T13 *s = calloc(1, sizeof *s); Buf ch = { 0 }; Share ks[2]; int nks = 1, i, r, type, len, alert = 0, hrr = 0, result = 0, got_cv = 0, creq = 0;
    const u8 *p, *e; u8 random[32], sid[32], *body, shared[66], th[64], es[64], hs_sec[64], c_hs[64], s_hs[64], tmp[64], zero[64] = { 0 };
    br_x509_minimal_context *xc = 0; const br_x509_class **xv; br_x509_pkey pk; u8 keybuf[1024]; int sharedlen = 0, cert_ok = 0;
    *out = 0; why[0] = 0; s->t = t; s->ms = 15000;
    random_bytes(random, 32); random_bytes(sid, 32);
    make_share(&ks[0], 0x1d);
    client_hello(&ch, host, random, sid, ks, nks, 0, 0);
    add_tr(s, ch.p, ch.n);
    if (!rec_send(s, 22, ch.p, ch.n)) { fail(why, wn, "%s", "the connection was cut off"); goto done; }
again:
    r = hs_next(s, &type, &body, &len, why, wn, &alert);
    if (r == -2) { snprintf(why, wn, "the site refused TLS 1.3 (%s)", alert_name(alert)); result = 2; goto done; }
    if (r == 0) { snprintf(why, wn, "the site closed the connection at the first message"); result = 2; goto done; }
    if (r < 0) goto done;
    if (type != HS_SH || len < 38) { fail(why, wn, "%s", "the site answered with something other than a ServerHello"); result = 2; goto done; }
    p = body + 2; e = body + len;
    { int is_hrr = !memcmp(p, hrr_random, 32), sv = 0, group = 0, keylen = 0, cookielen = 0; const u8 *key = 0, *cookie = 0, *x;
      p += 32; p += 1 + p[0];
      if (p + 3 > e) { fail(why, wn, "%s", "a broken ServerHello"); goto done; }
      s->suite = g16(p); p += 3;
      if (p + 2 <= e) { x = p + 2 + g16(p); if (x > e) x = e; p += 2;
          while (p + 4 <= x) { int et = g16(p), el = g16(p + 2); const u8 *d = p + 4; if (d + el > x) break;
              if (et == 43 && el == 2) sv = g16(d);
              else if (et == 51) { group = g16(d); if (!is_hrr && el >= 4) { keylen = g16(d + 2); key = d + 4; if (key + keylen > d + el) key = 0; } }
              else if (et == 44 && el >= 2) { cookielen = g16(d); cookie = d + 2; }
              p = d + el; } }
      if (sv != 0x0304) { snprintf(why, wn, "the site only speaks TLS 1.2 or older"); result = 2; goto done; }
      if (s->suite != 0x1301 && s->suite != 0x1302 && s->suite != 0x1303) { fail(why, wn, "%s", "the site chose a cipher that was not offered"); goto done; }
      s->hc = s->suite == 0x1302 ? &br_sha384_vtable : &br_sha256_vtable; s->hlen = s->suite == 0x1302 ? 48 : 32;
      if (is_hrr) {
          u8 mh[4 + 64];
          if (hrr || (group != 0x1d && group != 0x17 && group != 0x18)) { fail(why, wn, "%s", "the site asked for a key exchange that is not offered"); goto done; }
          hrr = 1;
          mh[0] = HS_MHASH; mh[1] = 0; mh[2] = 0; mh[3] = s->hlen; hash_of(s->hc, s->tr, s->trn, mh + 4);     /* the first ClientHello, as its hash */
          s->trn = 0; add_tr(s, mh, 4 + s->hlen); add_tr(s, body - 4, len + 4);
          for (i = 0; i < nks && ks[i].group != group; i++);
          if (i < nks) ks[0] = ks[i]; else make_share(&ks[0], group);
          nks = 1;
          { u8 ck[512]; if (cookie && cookielen > (int)sizeof ck) cookie = 0; if (cookie) memcpy(ck, cookie, cookielen);
            client_hello(&ch, host, random, sid, ks, nks, cookie ? ck : 0, cookielen); }
          add_tr(s, ch.p, ch.n);
          { u8 ccs = 1; rec_send(s, 20, &ccs, 1); }
          if (!rec_send(s, 22, ch.p, ch.n)) { fail(why, wn, "%s", "the connection was cut off"); goto done; }
          goto again;
      }
      for (i = 0; i < nks && ks[i].group != group; i++);
      { Sec sq; sq.k = &ks[i]; sq.peer = key; sq.pl = keylen; sq.out = shared; sq.ol = &sharedlen;
      if (i == nks || !key || fib_offload(secret_, &sq) != 1) { fail(why, wn, "%s", "the key exchange with the site failed"); goto done; } }
    }
    add_tr(s, body - 4, len + 4);
    /* key schedule up to the handshake secrets */
    hmac(s->hc, zero, s->hlen, zero, s->hlen, es);                        /* early secret */
    hash_of(s->hc, "", 0, th); derive(s, es, "derived", th, tmp);
    hmac(s->hc, tmp, s->hlen, shared, sharedlen, hs_sec);                  /* handshake secret */
    transcript(s, th); derive(s, hs_sec, "c hs traffic", th, c_hs); derive(s, hs_sec, "s hs traffic", th, s_hs);
    dir_set(s, &s->rd, s_hs);
    /* the server's encrypted messages */
    xc = calloc(1, sizeof *xc);
    for (;;) {
        r = hs_next(s, &type, &body, &len, why, wn, &alert);
        if (r == -2) { snprintf(why, wn, "the site ended the handshake (%s)", alert_name(alert)); goto done; }
        if (r <= 0) { fail(why, wn, "%s", "the connection was cut off during the handshake"); goto done; }
        if (type == HS_EE || type == HS_CREQ) { if (type == HS_CREQ) creq = 1; add_tr(s, body - 4, len + 4); continue; }
        if (type == HS_CERT) {
            unsigned usages = 0; const br_x509_pkey *k; Chain cq; u8 ch_[32]; int kn;
            hash_of(&br_sha256_vtable, body, len, ch_); for (kn = 0; kn < nknown && kn < 24; kn++) if (!memcmp(known[kn].h, ch_, 32) && !stricmp(known[kn].host, host)) break;
            if (kn < nknown && kn < 24) { pk = known[kn].pk; memcpy(keybuf, known[kn].key, sizeof keybuf); if (pk.key_type == BR_KEYTYPE_RSA) pk.key.rsa.n = keybuf, pk.key.rsa.e = keybuf + pk.key.rsa.nlen; else pk.key.ec.q = keybuf; cert_ok = 1; add_tr(s, body - 4, len + 4); continue; }
            if (!tls_x509_prepare(xc, why, wn)) goto done;
            xv = &xc->vtable; cq.xc = xc; cq.host = host; cq.q = body; cq.qe = body + len; cq.none = 0; r = fib_offload(chain_, &cq);
            if (cq.none) { fail(why, wn, "%s", "not safe: the site sent no certificate"); goto done; }
            if (r) {
                if (r == BR_ERR_X509_NOT_TRUSTED) snprintf(why, wn, "not safe: the certificate is not from a trusted issuer");
                else if (r == BR_ERR_X509_EXPIRED) snprintf(why, wn, "not safe: the certificate has expired (or this PC's clock is wrong)");
                else if (r == BR_ERR_X509_BAD_SERVER_NAME) snprintf(why, wn, "not safe: the certificate belongs to another site");
                else snprintf(why, wn, "not safe: the certificate could not be checked (%d)", r);
                goto done;
            }
            k = (*xv)->get_pkey(xv, &usages);
            if (!k || !(usages & BR_KEYTYPE_SIGN)) { fail(why, wn, "%s", "not safe: the certificate's key may not sign"); goto done; }
            pk = *k;                                                        /* keep a copy: the context is reused */
            if (pk.key_type == BR_KEYTYPE_RSA) { if (pk.key.rsa.nlen + pk.key.rsa.elen > sizeof keybuf) goto done; memcpy(keybuf, pk.key.rsa.n, pk.key.rsa.nlen); memcpy(keybuf + pk.key.rsa.nlen, pk.key.rsa.e, pk.key.rsa.elen); pk.key.rsa.n = keybuf; pk.key.rsa.e = keybuf + pk.key.rsa.nlen; }
            else { if (pk.key.ec.qlen > sizeof keybuf) goto done; memcpy(keybuf, pk.key.ec.q, pk.key.ec.qlen); pk.key.ec.q = keybuf; }
            if (strlen(host) < 100) { kn = nknown++ % 24; memcpy(known[kn].h, ch_, 32); strcpy(known[kn].host, host); known[kn].pk = pk; memcpy(known[kn].key, keybuf, sizeof keybuf); }
            cert_ok = 1; add_tr(s, body - 4, len + 4); continue;
        }
        if (type == HS_CV) {
            u8 content[64 + 34 + 64], h[64]; int alg = len >= 4 ? g16(body) : 0, sl = len >= 4 ? g16(body + 2) : 0, ok = 0; const br_hash_class *sh; int shl;
            if (!cert_ok || sl + 4 > len) { fail(why, wn, "%s", "the site's signature came without a certificate"); goto done; }
            memset(content, 0x20, 64); memcpy(content + 64, "TLS 1.3, server CertificateVerify", 34); transcript(s, content + 98);
            sh = (alg & 0xff) == 3 ? ((alg >> 8) == 4 ? &br_sha256_vtable : (alg >> 8) == 5 ? &br_sha384_vtable : &br_sha512_vtable)
               : alg == 0x0804 ? &br_sha256_vtable : alg == 0x0805 ? &br_sha384_vtable : alg == 0x0806 ? &br_sha512_vtable : 0;
            if (!sh) { snprintf(why, wn, "the site signed with an unsupported method (%04x)", alg); goto done; }
            shl = (int)(sh->desc >> BR_HASHDESC_OUT_OFF & BR_HASHDESC_OUT_MASK);
            hash_of(sh, content, 98 + s->hlen, h);
            { Sig sq; sq.pk = &pk; sq.sh = sh; sq.alg = alg; sq.shl = shl; sq.sl = sl; sq.h = h; sq.sig = body + 4; ok = fib_offload(sig_, &sq) == 1; }
            if (!ok) { fail(why, wn, "%s", "not safe: the site's signature does not match its certificate"); goto done; }
            got_cv = 1; add_tr(s, body - 4, len + 4); continue;
        }
        if (type == HS_FIN) {
            u8 fk[64], want[64];
            if (!got_cv) { fail(why, wn, "%s", "not safe: the site did not prove it holds its certificate"); goto done; }
            expand_label(s, s_hs, "finished", 0, 0, fk, s->hlen); transcript(s, th); hmac(s->hc, fk, s->hlen, th, s->hlen, want);
            if (len != s->hlen || memcmp(want, body, s->hlen)) { fail(why, wn, "%s", "the handshake did not check out (Finished)"); goto done; }
            add_tr(s, body - 4, len + 4);
            break;
        }
        snprintf(why, wn, "the site sent an unexpected handshake message (%d)", type); goto done;
    }
    /* application secrets, then our side */
    { u8 ms_[64], d2[64];
      hash_of(s->hc, "", 0, th); derive(s, hs_sec, "derived", th, d2); hmac(s->hc, d2, s->hlen, zero, s->hlen, ms_);
      transcript(s, th); derive(s, ms_, "c ap traffic", th, s->c_ap); derive(s, ms_, "s ap traffic", th, s->s_ap); }
    { u8 ccs = 1; if (!hrr) rec_send(s, 20, &ccs, 1); }
    dir_set(s, &s->wr, c_hs);
    if (creq) { u8 c[8] = { HS_CERT, 0, 0, 4, 0, 0, 0, 0 }; add_tr(s, c, 8); rec_send(s, 22, c, 8); }
    { u8 fk[64], f[4 + 64]; expand_label(s, c_hs, "finished", 0, 0, fk, s->hlen); transcript(s, th);
      f[0] = HS_FIN; f[1] = 0; f[2] = 0; f[3] = s->hlen; hmac(s->hc, fk, s->hlen, th, s->hlen, f + 4);
      if (!rec_send(s, 22, f, 4 + s->hlen)) { fail(why, wn, "%s", "the connection was cut off"); goto done; } }
    dir_set(s, &s->wr, s->c_ap); dir_set(s, &s->rd, s->s_ap);
    result = 1;
done:
    free(ch.p); free(xc);
    if (result == 1) { *out = s; return 1; }
    free(s->tr); free(s->hs); free(s); return result;
}

static void key_update(T13 *s, Dir *d, u8 *secret) { u8 n[64]; expand_label(s, secret, "traffic upd", 0, 0, n, s->hlen); memcpy(secret, n, s->hlen); dir_set(s, d, secret); }
int t13_read(T13 *s, void *out, int cap, char *why, int wn) {
    for (;;) {
        int r;
        if (s->rectype == 23 && s->recpos < s->recn) { int k = s->recn - s->recpos; if (k > cap) k = cap; memcpy(out, s->rec + s->recpos, k); s->recpos += k; return k; }
        if (s->closed) return 0;
        r = rec_recv(s, why, wn);
        if (r == 0) return 0;                                       /* closed without close_notify: treated as the end */
        if (r < 0) return -1;
        if (s->rectype == 21) { if (s->recn >= 2 && s->rec[1] == 0) { s->closed = 1; return 0; } snprintf(why, wn, "the site ended the connection (%s)", alert_name(s->recn >= 2 ? s->rec[1] : 0)); return -1; }
        if (s->rectype == 22) {                                     /* after the handshake: tickets (ignored) and key updates */
            int p = 0;
            while (p + 4 <= s->recn) { int t = s->rec[p], l = g24(s->rec + p + 1);
                if (t == HS_KU && l == 1) { int ask = s->rec[p + 4]; key_update(s, &s->rd, s->s_ap);
                    if (ask) { u8 m[5] = { HS_KU, 0, 0, 1, 0 }; rec_send(s, 22, m, 5); key_update(s, &s->wr, s->c_ap); } }
                p += 4 + l; }
            s->recn = 0; continue;
        }
        if (s->rectype != 23) { s->recn = 0; continue; }
    }
}
int t13_write(T13 *s, const void *d, int n, char *why, int wn) { if (!rec_send(s, 23, d, n)) { fail(why, wn, "%s", "the connection was cut off"); return -1; } return n; }
void t13_free(T13 *s) { if (!s) return; if (!s->closed) { u8 a[2] = { 1, 0 }; rec_send(s, 21, a, 2); } free(s->tr); free(s->hs); free(s); }
