/* The TLS 1.3 client (src/kernel/tls13.c) on this computer, against OpenSSL's s_server. Run by tests/host/tls13_test.sh.
 * Usage: tls13_test <port> <host name> <ca.der> <path> [expect: ok | old | fail:<text>] [sha256 of the file] */
#define T13_TEST
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <unistd.h>
#include <poll.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <sys/random.h>
#include <time.h>
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef uint64_t u64;
#include "../../src/vendor/bearssl/bearssl.h"
typedef struct Tcp { int fd; } Tcp;
static int tcp_send(Tcp *t, const void *d, int n) { const u8 *p = d; int k = n; while (k > 0) { int r = (int)send(t->fd, p, k, MSG_NOSIGNAL); if (r <= 0) return -1; p += r; k -= r; } return n; }
static int tcp_recv(Tcp *t, void *d, int max, int ms) { struct pollfd f = { t->fd, POLLIN, 0 }; int r; if (poll(&f, 1, ms) <= 0) return -1; r = (int)recv(t->fd, d, max, 0); return r < 0 ? -1 : r; }
void random_bytes(void *p, int n) { if (getrandom(p, n, 0) != n) abort(); }
static u8 *ca; static size_t calen; static br_x509_trust_anchor anchor;
static void add_dn(void *c, const void *b, size_t n) { br_x500_name *d = c; d->data = realloc(d->data, d->len + n); memcpy(d->data + d->len, b, n); d->len += n; }
int tls_x509_prepare(br_x509_minimal_context *xc, char *why, int n);
#include "../../src/kernel/tls13.c"
int tls_x509_prepare(br_x509_minimal_context *xc, char *why, int n) {
    static const br_hash_class *hs[] = { &br_md5_vtable, &br_sha1_vtable, &br_sha224_vtable, &br_sha256_vtable, &br_sha384_vtable, &br_sha512_vtable }; int id;
    if (!anchor.dn.data) {
        br_x509_decoder_context dc; const br_x509_pkey *k;
        br_x509_decoder_init(&dc, add_dn, &anchor.dn); br_x509_decoder_push(&dc, ca, calen); k = br_x509_decoder_get_pkey(&dc);
        anchor.flags = BR_X509_TA_CA; anchor.pkey = *k;
        if (k->key_type == BR_KEYTYPE_RSA) { u8 *a = malloc(k->key.rsa.nlen), *b = malloc(k->key.rsa.elen); memcpy(a, k->key.rsa.n, k->key.rsa.nlen); memcpy(b, k->key.rsa.e, k->key.rsa.elen); anchor.pkey.key.rsa.n = a; anchor.pkey.key.rsa.e = b; }
        else { u8 *q = malloc(k->key.ec.qlen); memcpy(q, k->key.ec.q, k->key.ec.qlen); anchor.pkey.key.ec.q = q; }
    }
    br_x509_minimal_init(xc, &br_sha256_vtable, &anchor, 1);
    br_x509_minimal_set_rsa(xc, &br_rsa_i31_pkcs1_vrfy); br_x509_minimal_set_ecdsa(xc, &br_ec_all_m31, &br_ecdsa_i31_vrfy_asn1);
    for (id = br_sha256_ID; id <= br_sha512_ID; id++) br_x509_minimal_set_hash(xc, id, hs[id - 1]);
    { time_t now = time(0); br_x509_minimal_set_time(xc, (uint32_t)(now / 86400 + 719528), (uint32_t)(now % 86400)); }
    return 1;
}
int main(int argc, char **argv) {
    struct sockaddr_in a = { 0 }; Tcp t; T13 *s; char why[160] = "", req[300], buf[16384]; int r, n; FILE *f; long total = 0;
    const char *expect = argc > 5 ? argv[5] : "ok"; br_sha256_context sh; u8 dg[32]; char hex[65];
    if (argc < 5) { printf("usage\n"); return 2; }
    f = fopen(argv[3], "rb"); ca = malloc(1 << 16); calen = fread(ca, 1, 1 << 16, f); fclose(f);
    t.fd = socket(AF_INET, SOCK_STREAM, 0); a.sin_family = AF_INET; a.sin_port = htons(atoi(argv[1])); a.sin_addr.s_addr = htonl(0x7f000001);
    if (connect(t.fd, (struct sockaddr *)&a, sizeof a)) { printf("FAIL cannot connect\n"); return 1; }
    r = t13_open(&s, &t, argv[2], why, sizeof why);
    if (!strcmp(expect, "old")) { if (r == 2) { printf("ok (TLS 1.2 only, falls back: %s)\n", why); return 0; } printf("FAIL expected a fallback, got %d %s\n", r, why); return 1; }
    if (!strncmp(expect, "fail:", 5)) { if (r == 0 && strstr(why, expect + 5)) { printf("ok (refused: %s)\n", why); return 0; } printf("FAIL expected an error with '%s', got %d '%s'\n", expect + 5, r, why); return 1; }
    if (r != 1) { printf("FAIL handshake: %d %s\n", r, why); return 1; }
    n = snprintf(req, sizeof req, "GET /%s HTTP/1.0\r\nHost: %s\r\n\r\n", argv[4], argv[2]);
    if (t13_write(s, req, n, why, sizeof why) != n) { printf("FAIL write %s\n", why); return 1; }
    br_sha256_init(&sh);
    { int hdr = 1; char hb[4096]; int hn = 0;
      while ((r = t13_read(s, buf, sizeof buf, why, sizeof why)) > 0) {
          int off = 0;
          if (hdr) { int k = r < (int)sizeof hb - hn ? r : (int)sizeof hb - hn; char *e; memcpy(hb + hn, buf, k); hn += k; hb[hn < (int)sizeof hb ? hn : (int)sizeof hb - 1] = 0;
              if ((e = strstr(hb, "\r\n\r\n"))) { int body_at = (int)(e + 4 - hb), before = hn - k; hdr = 0; if (strncmp(hb, "HTTP/1.0 200", 12)) { printf("FAIL answer: %.60s\n", hb); return 1; } off = body_at - before; } else continue; }
          br_sha256_update(&sh, buf + off, r - off); total += r - off;
      } }
    if (r < 0) { printf("FAIL read: %s\n", why); return 1; }
    br_sha256_out(&sh, dg); for (n = 0; n < 32; n++) sprintf(hex + 2 * n, "%02x", dg[n]);
    if (argc > 6 && strcmp(hex, argv[6])) { printf("FAIL content differs (%ld bytes)\n", total); return 1; }
    printf("ok (%s, %ld bytes%s)\n", s->suite == 0x1301 ? "AES-128-GCM" : s->suite == 0x1302 ? "AES-256-GCM" : "ChaCha20-Poly1305", total, argc > 6 ? ", identical" : "");
    t13_free(s); close(t.fd); return 0;
}
