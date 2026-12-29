/* "testlink": another PC on the same network types, points, looks at the screen, reads the log and copies files here, to test sildenOS on real hardware.
 *
 * Off until somebody types "testlink on". Then this PC listens on one port, for addresses of its own network only (net.c, firewall.c), and only answers who knows
 * the code: 20 characters, 100 random bits, shown here and nowhere else. The code itself never goes over the network. Both sides make a new pair of X25519 keys for
 * every connection, and the first message carries an HMAC made with the code; without a right one nothing is sent back. What follows is ChaCha20-Poly1305 with keys
 * from both, so what somebody recorded stays closed even if the code is found later.
 *
 * While the PC is locked the link can do what anybody in front of it can: type, point and see the screen. Files, the log and a restart need an open PC, and only
 * "testlink on login" lets the link open it. The other side is tools/testlink.py.
 *
 *   PC there:  "SLDNLNK1", its public key (32), HMAC(code, "hello", key)          here:  public key (32), HMAC(code, "answer", both keys)
 *   then in both directions:  length (4), the text in cipher, tag (16). The number of the message is the nonce; a question is a letter and what belongs to it, an
 *   answer begins with 0 (well) or 1 (a sentence says what is wrong). */
#include "net.h"
#include "../vendor/bearssl/inner.h"
enum { PORT = 4747, NC = 3, MOST = 2 << 20, BIGGEST = 256 << 20 };
Tcp *tcp_accept(void); extern int listening, locked; int tcp_state(Tcp *t), tcp_ended(Tcp *t), tcp_room(Tcp *t), tcp_push(Tcp *t, const void *d, int n), tcp_pull(Tcp *t, void *d, int n); void tcp_close(Tcp *t); u32 tcp_from(Tcp *t);
int vault_write(const char *path, const void *d, size_t n); i64 vault_open(char *b, size_t n); u32 log_from(u32 from, char **o, u32 *start); u8 *shot_png(size_t *n); void pointer_link(int x, int y, int b, int wheel); EFI_FILE *file_open(const char *path, int write);
static const char CFG[] = "/system/testlink.key", letters[] = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789";
static char code[24]; static int opens, kept, unlock; static u8 key0[32];         /* opens: may unlock the PC */
typedef struct { Tcp *t; int open, over; u64 since, last; u8 kin[32], kout[32]; u64 nin, nout; u8 *in, *out; u32 have, room, on, oat; char path[300]; u8 *file; u32 fn, froom; } Conn;
static Conn con[NC]; static u64 seen, told;

static void mac(const u8 *k, const char *what, const u8 *a, int an, const u8 *b, int bn, u8 *o) { br_hmac_key_context kc; br_hmac_context h; br_hmac_key_init(&kc, &br_sha256_vtable, k, 32); br_hmac_init(&h, &kc, 0); br_hmac_update(&h, what, strlen(what)); br_hmac_update(&h, a, an); br_hmac_update(&h, b, bn); br_hmac_out(&h, o); }
static int same(const u8 *a, const u8 *b, int n) { int x = 0; while (n--) x |= *a++ ^ *b++; return !x; }
static void nonce(u64 n, u8 *o) { memset(o, 0, 12); memcpy(o, &n, 8); }
static void drop(Conn *c) { if (c->t) tcp_close(c->t); free(c->in); free(c->out); free(c->file); memset(c, 0, sizeof *c); }
static void use_code(void) { u8 z[32]; memset(z, 0, 32); mac(z, "sildenOS testlink 1", (u8 *)code, 20, 0, 0, key0); }
static int save_(void) { char b[80]; snprintf(b, sizeof b, "code=%s\nlogin=%d\n", code, opens); return kept = !sys.readonly && vault_write(CFG, b, strlen(b)); }
static void load_(void) { size_t n; i64 l; char v[24], *t = read_file(CFG, &n); if (!t) return; if ((l = vault_open(t, n)) > 0 && cfg_get(t, "code", v, sizeof v) && strlen(v) == 20) { strcpy(code, v); if (cfg_get(t, "login", v, sizeof v)) opens = atoi(v) == 1; kept = 1; use_code(); listening = PORT; klog("testlink: on, port %d\n", PORT); } free(t); }
static void new_code(void) { u8 r[20]; int i; random_bytes(r, 20); for (i = 0; i < 20; i++) code[i] = letters[r[i] & 31]; code[20] = 0; use_code(); }

/* an answer: first how it went, then what was asked for. The text goes into the cipher where it lies */
static void answer(Conn *c, int bad, const void *d, u32 n) {
    u8 iv[12]; u32 l = n + 1; if (!(c->out = malloc(n + 21))) { c->over = 1; return; } memcpy(c->out, &l, 4); c->out[4] = bad; memcpy(c->out + 5, d, n); nonce(c->nout++, iv);
    br_poly1305_ctmul_run(c->kout, iv, c->out + 4, l, c->out, 4, c->out + 4 + l, br_chacha20_ct_run, 1); c->on = l + 20; c->oat = 0;
}
static void no(Conn *c, const char *why) { answer(c, 1, why, strlen(why)); }
static void yes(Conn *c, const char *what) { answer(c, 0, what, strlen(what)); }
static u32 g32_(const u8 *p) { u32 x; memcpy(&x, p, 4); return x; }

/* keys from the other PC, taken by try_key() in input.c as if they were typed */
static Key kq[1024]; static int kh, kt;
int testlink_key(Key *k) { if (kt == kh) return 0; *k = kq[kt]; kt = (kt + 1) & 1023; return 1; }
int testlink_unlock(void) { int u = unlock; unlock = 0; return u; }             /* from the form in login.c */

/* one question: a letter, then n bytes */
static void serve(Conn *c, const u8 *p, u32 n) {
    char b[700]; int op = *p++, open_ = !locked || opens; n--;
    if (op == 'Q') { snprintf(b, sizeof b, "version=%s\nsnapshot=%s\nlocked=%d\nlogin=%d\nup=%llu\nscreen=%dx%d\nkeys=%d\n", OS_VERSION, sys.snapshot, locked, opens, (unsigned long long)ticks_ms(), sys.cols * sys.fw, sys.rows * sys.fh, (kh - kt) & 1023); yes(c, b); return; }
    if (op == 'K') { u32 i, m = n / 6; if (m > (u32)(1023 - ((kh - kt) & 1023))) { no(c, "too many keys at once"); return; } for (i = 0; i < m; i++, p += 6) { Key *k = &kq[kh]; memset(k, 0, sizeof *k); k->ch = (int)g32_(p); k->key = p[4]; k->shift = p[5] & 1; k->ctrl = p[5] >> 1 & 1; k->alt = p[5] >> 2 & 1; k->logo = p[5] >> 3 & 1; if (k->ch < 0 || k->ch > 0x10ffff || (!k->ch && !k->key)) continue; kh = (kh + 1) & 1023; } yes(c, ""); return; }
    if (op == 'M' && n >= 6) { pointer_link(p[0] | p[1] << 8, p[2] | p[3] << 8, p[4] & 7, (int)(signed char)p[5]); yes(c, ""); return; }
    if (op == 'S') { size_t m; u8 *d = shot_png(&m); if (!d) { no(c, "there is no picture of the screen just now"); return; } answer(c, 0, d, (u32)m); free(d); return; }
    if (op == 'U') { if (!locked) { yes(c, "it is not locked"); return; } if (!opens) { no(c, "the link may not unlock this PC (testlink on login allows it)"); return; } klog("testlink: unlocks the PC\n"); unlock = 1; yes(c, ""); return; }
    if (!open_) { no(c, "the PC is locked"); return; }
    if (op == 'L' && n >= 4) { u32 h[2]; char *t, *o; h[0] = log_from(g32_(p), &t, &h[1]); if (!t || !(o = malloc(h[0] - h[1] + 8))) { free(t); no(c, "not enough memory"); return; } memcpy(o, h, 8); memcpy(o + 8, t, h[0] - h[1]); answer(c, 0, o, h[0] - h[1] + 8); free(o); free(t); return; }
    if (op == 'R') { klog("testlink: restarts the PC\n"); reboot(0); }
    if ((op == 'G' || op == 'P') && n >= 5) {                                   /* a place in the file, its name with a 0 behind it, and for P a part of it */
        u32 at = g32_(p), l; p += 4; n -= 4; for (l = 0; l < n && p[l]; l++); if (l == n || l >= sizeof c->path || p[0] != '/') { no(c, "that is no name of a file"); return; }
        if (op == 'G') { EFI_FILE *f; u8 *d; u64 m = 1 << 20; if (exists((char *)p) != 1 || !(f = file_open((char *)p, 0))) { no(c, "there is no such file"); return; } if (!(d = malloc(m))) { f->Close(f); no(c, "not enough memory"); return; } if (EFI_ERR(f->SetPosition(f, at)) || EFI_ERR(f->Read(f, &m, d))) no(c, "it cannot be read"); else answer(c, 0, d, (u32)m); f->Close(f); free(d); return; }
        if (!at) { free(c->file); c->file = 0; c->fn = c->froom = 0; strcpy(c->path, (char *)p); } p += l + 1; n -= l + 1; if (at != c->fn || strcmp(c->path, (char *)p - l - 1)) { no(c, "a part is missing"); return; }
        if (!n && at) { int ok = write_file(c->path, c->file, c->fn); klog("testlink: wrote %s, %u bytes: %s\n", c->path, c->fn, ok ? "ok" : "failed"); free(c->file); c->file = 0; c->fn = c->froom = 0; if (ok) yes(c, ""); else no(c, "it cannot be written"); return; }      /* an empty part ends it */
        if (c->fn + n > BIGGEST) { no(c, "the file is too large"); return; } if (c->fn + n > c->froom) { u32 r = c->froom * 2 > c->fn + n ? c->froom * 2 : c->fn + n + 65536; u8 *q = realloc(c->file, r); if (!q) { no(c, "not enough memory"); return; } c->file = q; c->froom = r; } memcpy(c->file + c->fn, p, n); c->fn += n; yes(c, ""); return;
    }
    no(c, "that is not a question I know");
}
static int hello(Conn *c) {
    const br_ec_impl *ec = &br_ec_all_m31; u8 priv[32], both[96], m[32], prk[32], pt[32]; size_t xl, xo; int i, z = 0; const u8 *p = c->in + 8;
    mac(key0, "hello", p, 32, 0, 0, m); if (memcmp(c->in, "SLDNLNK1", 8) || !same(m, p + 32, 32)) { static int n; if (n++ < 20) klog("testlink: %d.%d.%d.%d does not know the code\n", IP4(tcp_from(c->t))); return 0; }
    random_bytes(priv, 32); memcpy(both + 32, p, 32); if (ec->mulgen(both + 64, priv, 32, BR_EC_curve25519) != 32) return 0;
    memcpy(pt, p, 32); if (!ec->mul(pt, 32, priv, 32, BR_EC_curve25519)) return 0; xo = ec->xoff(BR_EC_curve25519, &xl); memcpy(both, pt + xo, 32); for (i = 0; i < 32; i++) z |= both[i]; if (!z) return 0;
    mac(key0, "keys", both, 96, 0, 0, prk); mac(prk, "there", 0, 0, 0, 0, c->kin); mac(prk, "here", 0, 0, 0, 0, c->kout);
    if (!(c->out = malloc(64))) return 0; memcpy(c->out, both + 64, 32); mac(key0, "answer", both + 32, 64, 0, 0, c->out + 32); c->on = 64; c->oat = 0; memset(priv, 0, 32); memset(both, 0, 96); memset(prk, 0, 32);
    c->open = 1; return 1;
}
static void step(Conn *c) {
    u32 need; int k; u64 t = ticks_ms();
    while (c->oat < c->on && (k = tcp_room(c->t)) > 0) { if ((u32)k > c->on - c->oat) k = c->on - c->oat; tcp_push(c->t, c->out + c->oat, k); c->oat += k; c->last = t; } if (c->oat < c->on) return; free(c->out); c->out = 0; c->on = c->oat = 0;
    if (c->over) return;
    for (;;) {
        need = !c->open ? 72 : c->have < 4 ? 4 : g32_(c->in) + 20; if (c->open && c->have >= 4 && (need < 21 || need > MOST + 20)) { c->over = 1; return; }
        if (need > c->room) { u8 *q = realloc(c->in, need); if (!q) { c->over = 1; return; } c->in = q; c->room = need; }
        if (c->have < need) { if ((k = tcp_pull(c->t, c->in + c->have, need - c->have)) <= 0) return; c->have += k; c->last = t; continue; } if (need == 4) continue;
        if (!c->open) { if (!hello(c)) c->over = 1; c->have = 0; return; }
        { u8 iv[12], tag[16]; u32 l = need - 20; nonce(c->nin++, iv); br_poly1305_ctmul_run(c->kin, iv, c->in + 4, l, c->in, 4, tag, br_chacha20_ct_run, 0); if (!same(tag, c->in + 4 + l, 16)) { c->over = 1; return; }
          if (c->nin == 1 && (!told || t - told > 600000)) { char s[24]; snprintf(s, sizeof s, "%d.%d.%d.%d", IP4(tcp_from(c->t))); klog("testlink: %s is connected\n", s); notify(C_GW, "", "Test link", "%s now controls this PC. testlink off ends it", s); } told = seen = t; c->have = 0; serve(c, c->in + 4, l); return; }
    }
}
int testlink_state(void) { return !listening ? 0 : seen && ticks_ms() - seen < 15000 ? 2 : 1; }      /* 1: on, 2: in use */
int testlink_busy(void) { int i; if (!listening) return 0; for (i = 0; i < NC; i++) if (con[i].t && ticks_ms() - con[i].last < 3000) return 1; return 0; }
void testlink_tick(void) {                                                     /* from getkey(), so also while the PC is locked */
    static int ready, was; int i, s; Tcp *t; u64 n; if (!ready) { if (sys.safemode || sys.installer) return; ready = 1; load_(); } s = testlink_state(); if (s != was) was = s, redraw(); if (!listening) return; n = ticks_ms();
    for (i = 0; i < NC; i++) if (!con[i].t && (t = tcp_accept())) con[i].t = t, con[i].since = con[i].last = n;      /* all in use: the others wait */
    for (i = 0; i < NC; i++) { Conn *c = &con[i]; if (!c->t) continue; if (tcp_state(c->t) == 2) step(c); n = ticks_ms(); if (tcp_state(c->t) != 2 || c->over || (!c->out && tcp_ended(c->t)) || (!c->open && n - c->since > 5000) || n - c->last > 600000) drop(c); }
}
static void show(void) {
    if (!listening) { printf("The test link is " T_OK "off" T_TEXT ". Nobody can reach this PC.\n"); return; }
    printf(T_GW "The test link is on." T_TEXT " Whoever has this code can use this PC from your network%s.\n\n", opens ? ", and can unlock it without the password" : "");
    printf(T_SUB "  address   " T_TEXT); if (net.state == 2) printf("%d.%d.%d.%d\n", IP4(net.ip)); else printf("not connected to a network\n");
    printf(T_SUB "  code      " T_HI "%.5s-%.5s-%.5s-%.5s" T_TEXT "\n\n%s", code, code + 5, code + 10, code + 15, kept ? "It stays on after a restart. testlink off ends it.\n" : "It ends with the next restart: this PC cannot keep the code safely.\n");
}
int c_testlink(int c, char **v) {
    int i, on = c > 1 && !strcmp(v[1], "on"), login = c > 2 && !strcmp(v[2], "login");
    if (c == 1) { show(); if (!listening) printf("testlink on switches it on, for a PC that is only there for tests.\n"); return 0; }
    if (c == 2 && !strcmp(v[1], "off")) { for (i = 0; i < NC; i++) if (con[i].t) drop(&con[i]); while (1) { Tcp *t = tcp_accept(); if (!t) break; tcp_close(t); } listening = 0; kh = kt = unlock = opens = 0; seen = told = 0; memset(code, 0, sizeof code); memset(key0, 0, 32); if (exists(CFG) == 1 && !remove_path(CFG)) { printf(T_BAD "It is off now, but %s could not be deleted: it will be on again after a restart." T_TEXT "\n", CFG); return 1; } klog("testlink: off\n"); show(); redraw(); return 0; }
    if ((on && (c == 2 || (c == 3 && login))) || (c == 2 && !strcmp(v[1], "new"))) {
        if (sys.safemode || sys.installer) { printf("Not in safe mode, and not in the installer.\n"); return 1; } if (!on && !listening) { printf("It is off. testlink on makes a code.\n"); return 1; }
        if (on) opens = login; if (!on) for (i = 0; i < NC; i++) if (con[i].t) drop(&con[i]); if (!listening || !on) new_code(); listening = PORT; save_(); klog("testlink: on, port %d\n", PORT); show(); redraw(); return 0; }
    printf("usage: testlink             is it on? Its address and code\n       testlink on          another PC on your network can type, look and copy files here, with the code\n       testlink on login    it can also unlock this PC, for tests that restart it\n       testlink new         another code: the old one is worth nothing any more\n       testlink off         nobody can reach this PC\n"); return 1;
}
