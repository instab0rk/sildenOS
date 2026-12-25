/* HTTPS: TLS 1.3 (tls13.c) when the site speaks it, otherwise BearSSL's TLS 1.2. Certificates are always checked. */
#include "../vendor/bearssl/bearssl.h"
#include "silden.h"
void random_bytes(void *p, int n); extern int *nobreak; void klog(const char *f, ...);
typedef struct T13 T13;
int t13_open(T13 **out, Tcp *t, const char *host, char *why, int wn); int t13_read(T13 *s, void *out, int cap, char *why, int wn);
int t13_write(T13 *s, const void *d, int n, char *why, int wn); void t13_free(T13 *s);

typedef struct Tls { br_ssl_client_context cc; br_x509_minimal_context xc; br_sslio_context io; Tcp *t; u8 *buf; int ms; T13 *t13; } Tls;
static char old_sites[16][80]; static int nold;                      /* sites that turned out to speak only TLS 1.2 */
static br_x509_trust_anchor *ta; static int nta;

static void add_dn(void *c, const void *b, size_t n) { br_x500_name *d = c; d->data = realloc(d->data, d->len + n); memcpy(d->data + d->len, b, n); d->len += n; }
static u8 *dup_(const void *p, size_t n) { u8 *q = malloc(n + 1); memcpy(q, p, n); return q; }
/* certs/roots.der: the Mozilla root certificates, one after the other */
static int load_roots(void) {
    size_t n, o = 0; u8 *d; br_x509_decoder_context *dc; int cap = 200;
    if (nta) return 1;
    if (!(d = (u8 *)read_file("/src/certs/roots.der", &n))) return 0;
    ta = calloc(cap, sizeof *ta); dc = malloc(sizeof *dc);
    while (o + 4 < n && d[o] == 0x30 && d[o + 1] == 0x82 && nta < cap) {
        size_t l = 4 + (d[o + 2] << 8 | d[o + 3]); br_x509_trust_anchor *a = &ta[nta]; br_x509_pkey *k;
        if (o + l > n) break;
        memset(a, 0, sizeof *a); br_x509_decoder_init(dc, add_dn, &a->dn); br_x509_decoder_push(dc, d + o, l); o += l;
        if (!(k = br_x509_decoder_get_pkey(dc))) continue;
        if (br_x509_decoder_isCA(dc)) a->flags = BR_X509_TA_CA;
        a->pkey.key_type = k->key_type;
        if (k->key_type == BR_KEYTYPE_RSA) { a->pkey.key.rsa.nlen = k->key.rsa.nlen; a->pkey.key.rsa.n = dup_(k->key.rsa.n, k->key.rsa.nlen); a->pkey.key.rsa.elen = k->key.rsa.elen; a->pkey.key.rsa.e = dup_(k->key.rsa.e, k->key.rsa.elen); }
        else { a->pkey.key.ec.curve = k->key.ec.curve; a->pkey.key.ec.qlen = k->key.ec.qlen; a->pkey.key.ec.q = dup_(k->key.ec.q, k->key.ec.qlen); }
        nta++;
    }
    free(dc); free(d); return nta > 0;
}
static int lo_read(void *c, unsigned char *b, size_t n) { Tls *s = c; int r = tcp_recv(s->t, b, (int)n, s->ms); return r > 0 ? r : -1; }
static int lo_write(void *c, const unsigned char *b, size_t n) { Tls *s = c; return tcp_send(s->t, b, (int)n) > 0 ? (int)n : -1; }

static u32 days(int y, int m, int d) { static const int md[] = { 0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334 }; int leap = (y % 4 == 0 && y % 100) || y % 400 == 0; return 365u * y + (y + 3) / 4 - (y + 99) / 100 + (y + 399) / 400 + md[m - 1] + (m > 2 && leap) + d - 1; }

/* certificate checking, shared with tls13.c: the Mozilla roots, SHA-2, RSA and ECDSA, today's date */
int tls_x509_prepare(br_x509_minimal_context *xc, char *why, int n) {
    static const br_hash_class *hs[] = { &br_md5_vtable, &br_sha1_vtable, &br_sha224_vtable, &br_sha256_vtable, &br_sha384_vtable, &br_sha512_vtable }; int id; Clock c = now();
    if (!load_roots()) { snprintf(why, n, "/src/certs/roots.der is missing, so secure sites cannot be checked"); return 0; }
    br_x509_minimal_init(xc, &br_sha256_vtable, ta, nta);
    br_x509_minimal_set_rsa(xc, &br_rsa_i31_pkcs1_vrfy); br_x509_minimal_set_ecdsa(xc, &br_ec_all_m31, &br_ecdsa_i31_vrfy_asn1);
    for (id = br_sha256_ID; id <= br_sha512_ID; id++) br_x509_minimal_set_hash(xc, id, hs[id - 1]);
    br_x509_minimal_set_time(xc, days(c.year, c.month ? c.month : 1, c.day ? c.day : 1), c.hour * 3600 + c.min * 60 + c.sec);
    return 1;
}
/* a modern, small selection: forward secrecy and authenticated encryption only */
static void profile(Tls *s) {
    static const uint16_t suites[] = { BR_TLS_ECDHE_ECDSA_WITH_CHACHA20_POLY1305_SHA256, BR_TLS_ECDHE_RSA_WITH_CHACHA20_POLY1305_SHA256, BR_TLS_ECDHE_ECDSA_WITH_AES_128_GCM_SHA256, BR_TLS_ECDHE_RSA_WITH_AES_128_GCM_SHA256, BR_TLS_ECDHE_ECDSA_WITH_AES_256_GCM_SHA384, BR_TLS_ECDHE_RSA_WITH_AES_256_GCM_SHA384 };
    static const br_hash_class *hs[] = { &br_md5_vtable, &br_sha1_vtable, &br_sha224_vtable, &br_sha256_vtable, &br_sha384_vtable, &br_sha512_vtable };
    br_ssl_client_context *cc = &s->cc; br_x509_minimal_context *xc = &s->xc; int id;
    br_ssl_client_zero(cc); br_ssl_engine_set_versions(&cc->eng, BR_TLS12, BR_TLS12);
    br_x509_minimal_init(xc, &br_sha256_vtable, ta, nta);
    br_ssl_engine_set_suites(&cc->eng, suites, sizeof suites / sizeof *suites);
    br_ssl_client_set_rsapub(cc, &br_rsa_i31_public); br_ssl_engine_set_rsavrfy(&cc->eng, &br_rsa_i31_pkcs1_vrfy); br_ssl_engine_set_ec(&cc->eng, &br_ec_all_m31); br_ssl_engine_set_ecdsa(&cc->eng, &br_ecdsa_i31_vrfy_asn1);
    br_x509_minimal_set_rsa(xc, &br_rsa_i31_pkcs1_vrfy); br_x509_minimal_set_ecdsa(xc, &br_ec_all_m31, &br_ecdsa_i31_vrfy_asn1);
    for (id = br_sha256_ID; id <= br_sha512_ID; id++) { br_ssl_engine_set_hash(&cc->eng, id, hs[id - 1]); br_x509_minimal_set_hash(xc, id, hs[id - 1]); }
    br_ssl_engine_set_x509(&cc->eng, &xc->vtable);
    br_ssl_engine_set_prf_sha256(&cc->eng, &br_tls12_sha256_prf); br_ssl_engine_set_prf_sha384(&cc->eng, &br_tls12_sha384_prf);
    br_ssl_engine_set_gcm(&cc->eng, &br_sslrec_in_gcm_vtable, &br_sslrec_out_gcm_vtable); br_ssl_engine_set_aes_ctr(&cc->eng, &br_aes_ct64_ctr_vtable); br_ssl_engine_set_ghash(&cc->eng, &br_ghash_ctmul64);
    br_ssl_engine_set_chapol(&cc->eng, &br_sslrec_in_chapol_vtable, &br_sslrec_out_chapol_vtable); br_ssl_engine_set_chacha20(&cc->eng, &br_chacha20_ct_run); br_ssl_engine_set_poly1305(&cc->eng, &br_poly1305_ctmul_run);
}
static Tls *open12(Tcp *t, const char *host, char *why, int n) {
    Tls *s; u8 seed[64]; Clock c = now();
    if (!load_roots()) { snprintf(why, n, "/src/certs/roots.der is missing, so secure sites cannot be checked"); return 0; }
    s = calloc(1, sizeof *s); s->buf = malloc(BR_SSL_BUFSIZE_BIDI); s->t = t; s->ms = 15000;
    profile(s); br_ssl_engine_set_buffer(&s->cc.eng, s->buf, BR_SSL_BUFSIZE_BIDI, 1);
    random_bytes(seed, 64); br_ssl_engine_inject_entropy(&s->cc.eng, seed, 64);
    if (c.year < 2026) snprintf(why, n, "the clock says %d; secure sites need the right date", c.year);
    br_x509_minimal_set_time(&s->xc, days(c.year, c.month ? c.month : 1, c.day ? c.day : 1), c.hour * 3600 + c.min * 60 + c.sec);
    br_ssl_client_reset(&s->cc, host, 0);
    br_sslio_init(&s->io, &s->cc.eng, lo_read, s, lo_write, s);
    return s;
}
/* *t may be replaced: falling back to TLS 1.2 takes a new connection */
Tls *tls_open(Tcp **t, const char *host, int port, char *why, int n) {
    T13 *x; int i, r;
    for (i = 0; i < nold && stricmp(old_sites[i], host); i++);
    if (i == nold) {
        if (!load_roots()) { snprintf(why, n, "/src/certs/roots.der is missing, so secure sites cannot be checked"); return 0; }
        r = t13_open(&x, *t, host, why, n);
        if (r == 1) { Tls *s = calloc(1, sizeof *s); s->t13 = x; s->t = *t; return s; }
        if (r == 0) return 0;
        klog("tls: %s speaks TLS 1.2 (%s)\n", host, why);
        snprintf(old_sites[nold % 16], 80, "%s", host); if (nold < 16) nold++;
        why[0] = 0; tcp_close(*t);
        if (!(*t = tcp_open(host, port))) { snprintf(why, n, "%s", net_error()); return 0; }
    }
    return open12(*t, host, why, n);
}
int tls_version(Tls *s) { return s && s->t13 ? 13 : 12; }
static void explain(Tls *s, char *why, int n) {
    int e = br_ssl_engine_last_error(&s->cc.eng); if (!e || why[0]) return;
    if (e == BR_ERR_X509_NOT_TRUSTED) snprintf(why, n, "not safe: the certificate is not from a trusted issuer");
    else if (e == BR_ERR_X509_EXPIRED) snprintf(why, n, "not safe: the certificate has expired (or this PC's clock is wrong)");
    else if (e == BR_ERR_X509_BAD_SERVER_NAME) snprintf(why, n, "not safe: the certificate belongs to another site");
    else if (e >= 32 && e < 64) snprintf(why, n, "not safe: the certificate could not be checked (%d)", e);
    else if (e == BR_ERR_IO) snprintf(why, n, "the connection was cut off");
    else if (e >= 256) snprintf(why, n, "the site refused the secure connection (%d); it may need TLS 1.3", e & 255);
    else snprintf(why, n, "secure connection failed (%d)", e);
}
int tls_write(Tls *s, const void *d, int n, char *why, int wn) { if (s->t13) return t13_write(s->t13, d, n, why, wn); if (br_sslio_write_all(&s->io, d, n) < 0 || br_sslio_flush(&s->io) < 0) { explain(s, why, wn); return -1; } return n; }
int tls_read(Tls *s, void *d, int cap, char *why, int wn) { int r; if (s->t13) return t13_read(s->t13, d, cap, why, wn); r = br_sslio_read(&s->io, d, cap); if (r < 0) { if (br_ssl_engine_last_error(&s->cc.eng) == 0) return 0; explain(s, why, wn); return -1; } return r; }
void tls_free(Tls *s) { if (!s) return; if (s->t13) t13_free(s->t13); free(s->buf); free(s); }
