/* Finding and joining Wi-Fi networks: the real driver code (src/kernel/wifi.c, from the "wifi" command down to the
 * 802.11 frames) against a pretend card and pretend access points. The access points check the name and the password
 * themselves and do a real WPA2 handshake. Run by tests/host/wifi_test.sh. Not covered: the card itself. */
#define WIFI_TEST
#include "kernel.h"
static char scr_[1 << 16]; static int scrn;
static int out_(const char *f, ...) { va_list a; int n; va_start(a, f); n = vsnprintf(scr_ + scrn, sizeof scr_ - scrn, f, a); va_end(a); scrn += n; return n; }
#define printf out_
int bt_chip; static int rests; void bt_rest(int on) { rests = on; } int pci_first_state(int bdf, int how, void (*wait)(int ms)) { return 1; }
#include "../../src/kernel/wifi.c"
#undef printf
int printf(const char *, ...); char *getenv(const char *); char *strtok(char *, const char *);
/* ---- the kernel around it ---- */
Sys sys; EFI_BS *BS; EFI_ST *ST; EFI_HANDLE IH; static u64 us; static int fails;
static EFI_STATUS stall(u64 n) { us += n; return 0; }
u64 ticks_ms(void) { us += 5; return us / 1000; }
void sleep_ms(int ms) { us += (u64)ms * 1000; } void drowse(int n) { us += n; } u64 tsc_ms(void) { return 1000; } void check_break(void) {}
/* fibers (fiber.c), with the C library's own way to change stacks. most: the longest that the main core was held */
#include <ucontext.h>
static ucontext_t cmain, cfib; static void (*ffn)(void *); static int fstate, fin; static u64 fwake, most; static char fstack[1 << 20];
static void fentry(void) { ffn(0); fstate = 0; }
Fib *fib_go(void (*fn)(void *), void *a) { ffn = fn; fstate = 1; fwake = 0; getcontext(&cfib); cfib.uc_stack.ss_sp = fstack; cfib.uc_stack.ss_size = sizeof fstack; cfib.uc_link = &cmain; makecontext(&cfib, fentry, 0); return (Fib *)&cfib; }
int fib_on(void) { return fin; } void fib_dead(Fib *f, void (*fn)(void *)) {}
void fib_yield(void) { fin = 0; swapcontext(&cfib, &cmain); fin = 1; }
void fib_sleep(u64 t) { fwake = t; fib_yield(); }
int fib_run(void) { u64 t = us; if (!fstate || fin || fwake * 1000 > us) return 0; fwake = 0; fin = 1; swapcontext(&cmain, &cfib); fin = 0; if (us - t > most) most = us - t; return 1; }
static int turns; static void pump(void) { turns = 0; most = 0; while (fstate) { fib_run(); us += 1000; turns++; } }
void klog(const char *f, ...) {} void con_write(const char *s, size_t n) {} void redraw(void) {} void set_status(int c, const char *f, ...) {}
void *proto(EFI_HANDLE h, EFI_GUID g) { return 0; } u64 rdtsc_(void) { return us; }
void random_bytes(void *p, int n) { static u32 x = 12345; u8 *b = p; while (n--) { x = x * 1103515245 + 12345; *b++ = x >> 16; } }
static char cfg_[1000]; static int have_cfg;
char *read_file(const char *p, size_t *n) { char *r; if (strcmp(p, "/system/wifi.cfg") || !have_cfg) return 0; r = malloc(strlen(cfg_) + 1); strcpy(r, cfg_); return r; }
int write_file(const char *p, const void *d, size_t n) { if (!strcmp(p, "/system/wifi.cfg")) { memcpy(cfg_, d, n); cfg_[n] = 0; have_cfg = 1; } return 1; }
int write_note(const char *p, const char *t) { return write_file(p, t, strlen(t)); } static int offline; int net_online(void) { return !offline; }
char *cfg_get(const char *t, const char *key, char *o, int n) { int k = strlen(key); while (t && *t) { if (!strncmp(t, key, k) && t[k] == '=') { int i = 0; for (t += k + 1; *t && *t != '\n' && i < n - 1; ) o[i++] = *t++; o[i] = 0; return o; } t = strchr(t, '\n'); if (t) t++; } return 0; }
static const char *lines_[4]; static int nline; static const char *keys_ = "";
char *read_line(const char *prompt) { static char b[200]; out_("%s", prompt); strcpy(b, lines_[nline] ? lines_[nline++] : ""); return b; }
Key getkey(int ms) { Key k; memset(&k, 0, sizeof k); if (*keys_) k.ch = *keys_++; else k.key = K_ESC; return k; }
static EFI_STATUS memr(void *t, int w, int bar, u64 off, u64 n, void *b) { *(u32 *)b = 0; return 0; }
static EFI_STATUS memw(void *t, int w, int bar, u64 off, u64 n, void *b) { return 0; }

/* ---- the air ---- */
enum { SHOWN, EMPTY, ZEROS };
typedef struct { const char *ssid; int hide, chan, rssi; const char *pass; int refuses; u8 mac[6], pmk[32], anonce[32], ptk[48]; int joined, replay; int std, limit, asked; } AP;      /* std: 0 old, 1 n, 2 ac, 3 ax; limit: the newest it really accepts */
static AP ap[8]; static int nap, on_chan, legacy_seen, auths, assocs, tried_names;
static struct { u8 b[800]; int n; } fq[256]; static int fh, ft;
static void put_(const u8 *f, int n, int chan, int rssi) {          /* as the card delivers a frame: RXD, signal group, frame */
    u8 *b = fq[fh].b; memset(b, 0, 32);
    *(u32 *)b = (u32)(32 + n) | 2u << 27; *(u32 *)(b + 4) = 1u << 13; *(u32 *)(b + 12) = (u32)chan << 8;
    b[28] = b[29] = (u8)(rssi * 2 + 220); memcpy(b + 32, f, n); fq[fh].n = 32 + n; fh = (fh + 1) & 255;
}
static void rx_poll(void) { if (ft != fh) { int i = ft; ft = (ft + 1) & 255; if (fq[i].n) rx_handle(fq[i].b, fq[i].n); else W.scan_done = 1; } }
static int radar(int c) { return c >= 52 && c <= 144; }
static void announce(AP *a, int answer) {                            /* a beacon, or the answer to a probe request (with the name) */
    u8 f[400]; int n = 36, l = strlen(a->ssid);
    memset(f, 0, sizeof f); f[0] = answer ? 0x50 : 0x80; memset(f + 4, 0xff, 6); if (answer) memcpy(f + 4, W.mac, 6);
    memcpy(f + 10, a->mac, 6); memcpy(f + 16, a->mac, 6); f[32] = 100; f[34] = 1 | (a->pass ? 0x10 : 0);
    f[n++] = 0; if (answer || a->hide == SHOWN) { f[n++] = l; memcpy(f + n, a->ssid, l); n += l; } else if (a->hide == EMPTY) f[n++] = 0; else { f[n++] = l; n += l; }
    { static const u8 r[] = { 1, 8, 0x82, 0x84, 0x8b, 0x96, 0x0c, 0x12, 0x18, 0x24, 50, 4, 0x30, 0x48, 0x60, 0x6c }, r5[] = { 1, 8, 0x8c, 0x12, 0x98, 0x24, 0xb0, 0x48, 0x60, 0x6c }; const u8 *x = a->chan > 14 ? r5 : r; int k = a->chan > 14 ? sizeof r5 : sizeof r; memcpy(f + n, x, k); n += k; }
    f[n++] = 3; f[n++] = 1; f[n++] = a->chan;
    if (a->pass) { static const u8 rsn[] = { 48, 20, 1, 0, 0, 0x0f, 0xac, 4, 1, 0, 0, 0x0f, 0xac, 4, 1, 0, 0, 0x0f, 0xac, 2, 0, 0 }; memcpy(f + n, rsn, sizeof rsn); n += sizeof rsn; }
    if (a->std) { static const u8 ht[] = { 45, 26, 0xef, 0x09, 0x03, 0xff, 0xff, 0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0 }, op[] = { 61, 22, 100, 0x05 }, wmm[] = { 221, 24, 0, 0x50, 0xf2, 2, 1, 1, 0, 0 };
        memcpy(f + n, ht, 28); n += 28; memset(f + n, 0, 24); memcpy(f + n, op, 4); f[n + 2] = a->chan; n += 24; memset(f + n, 0, 26); memcpy(f + n, wmm, 10); n += 26; }
    if (a->std > 1) { static const u8 v[] = { 191, 12, 0xb2, 0x79, 0x8b, 0x33, 0xfa, 0xff, 0, 0, 0xfa, 0xff, 0, 0, 192, 5, 1, 106, 0, 0, 0 }; memcpy(f + n, v, sizeof v); n += sizeof v; }
    if (a->std > 2) { static const u8 h[] = { 255, 22, 35, 0x0d, 0x01, 0x08, 0x9a, 0x40, 0, 0x04, 0x70, 0x0c, 0x80, 0x1d, 0x83, 0x9f, 0x00, 0x0c, 0, 0, 0xfa, 0xff, 0xfa, 0xff, 255, 7, 36, 0xf4, 0x3f, 0, 0x2a, 0xfc, 0xff }; memcpy(f + n, h, 26 - 2); f[n + 1] = 22; n += 24; memcpy(f + n, h + 24, 9); n += 9; }
    put_(f, n, a->chan, a->rssi);
}
static struct { int tag, len, n; u8 b[64]; } told[64]; static int ntold; static int vht_seen, he_seen, rlm_bw, rlm_mid; static u8 action[64]; static int action_n, actions;      /* what the firmware was told last, and our last action frame */
static u8 *tag_(int t, int wt) { int i; for (i = ntold - 1; i >= 0; i--) if (told[i].tag == (wt ? 1000 : 0) + t) return told[i].b; return 0; }
static void note_(const u8 *m, int len, int wt) { int i, l; for (i = 0; i + 4 <= len && (l = m[i + 2] | m[i + 3] << 8); i += l) { int t = m[i] | m[i + 1] << 8; if (i + l > len) { fails++; printf("  FAIL  a part of a message is too long (%d)\n", t); return; } if (ntold == 64) memmove(told, told + 1, 63 * sizeof *told), ntold--; told[ntold].tag = t + (wt ? 1000 : 0); told[ntold].len = l; memcpy(told[ntold++].b, m + i, l < 64 ? l : 64); if (t == 13 && !wt) note_(m + i + 12, l - 12, 1); } }
static int listed(const u8 *m, int chan) { int i; for (i = 0; i < m[159] + m[826]; i++) { const u8 *c = m + (i < 32 ? 160 + i * 2 : 830 + (i - 32) * 2); if (c[1] == chan && c[0] == (chan > 14 ? 2 : 1)) return 1; } return 0; }
static int mcu_send(int kind, int id, int ext, int query, const void *data, int len, int wait) {
    const u8 *m = data; int i;
    if (kind == K_CE && id == 3) {                                      /* scan request, read as struct mt76_connac_hw_scan_req */
        int named = m[3] == 4, nl = *(u32 *)(m + 8);
        if (len != 1186 || (named ? m[4] != 1 || m[1185] != 1 || nl < 1 || nl > 32 : m[3] != 1 || m[4])) { fails++; printf("  FAIL  malformed scan request\n"); }
        tried_names += named;
        for (i = 0; i < nap; i++) if (listed(m, ap[i].chan)) {
            announce(&ap[i], 0);
            if (!radar(ap[i].chan) && (named ? nl == (int)strlen(ap[i].ssid) && !memcmp(m + 12, ap[i].ssid, nl) : ap[i].hide == SHOWN)) announce(&ap[i], 1);
            announce(&ap[i], 0);                                        /* and more beacons: they must not wipe the name */
        }
        fq[fh].n = 0; fh = (fh + 1) & 255;
    }
    if (kind == K_UNI && id == 0x27 && m[4] == 0) { on_chan = m[10]; W.roc_granted = 1; }
    if (kind == K_UNI && id == 0x03) for (i = 8; i + 4 <= len && *(u16 *)(m + i + 2); i += *(u16 *)(m + i + 2)) if (*(u16 *)(m + i) == 1) legacy_seen = *(u16 *)(m + i + 4);
    if (kind == K_UNI && id == 0x03) note_(m + 8, len - 8, 0);
    if (kind == K_UNI && id == 0x02) for (i = 4; i + 4 <= len && *(u16 *)(m + i + 2); i += *(u16 *)(m + i + 2)) { if (*(u16 *)(m + i) == 2) rlm_mid = m[i + 5], rlm_bw = m[i + 7]; if (*(u16 *)(m + i) == 5) he_seen = 1; }
    return 0;
}
static void eapol_out(AP *a, int info, const u8 *kd, int kl) {
    u8 f[400], *e = f + 32, mic[20]; int n = 99 + kl;
    memset(f, 0, sizeof f); f[0] = 0x08; f[1] = 0x02; memcpy(f + 4, W.mac, 6); memcpy(f + 10, a->mac, 6); memcpy(f + 16, a->mac, 6);
    memcpy(f + 24, "\xaa\xaa\x03\x00\x00\x00\x88\x8e", 8);
    e[0] = 2; e[1] = 3; e[2] = (n - 4) >> 8; e[3] = n - 4; e[4] = 2; e[5] = info >> 8; e[6] = info; e[8] = 16; e[16] = ++a->replay;
    memcpy(e + 17, a->anonce, 32); e[98] = kl; if (kl) memcpy(e + 99, kd, kl);
    if (info & 0x100) { wpa_hmac_sha1(a->ptk, 16, e, n, mic); memcpy(e + 81, mic, 16); }
    put_(f, 32 + n, a->chan, a->rssi);
}
static int tx80211(const u8 *f, int len, int wcid, int fixed, int protect) {
    AP *a = 0; int i; u8 r[40];
    for (i = 0; i < nap; i++) if (!memcmp(ap[i].mac, f + 4, 6) && ap[i].chan == on_chan) a = &ap[i];
    if (!a) return 1;
    memset(r, 0, sizeof r); memcpy(r + 4, W.mac, 6); memcpy(r + 10, a->mac, 6); memcpy(r + 16, a->mac, 6);
    if (f[0] == 0xb0) { auths++; r[0] = 0xb0; r[26] = 2; put_(r, 30, a->chan, a->rssi); }
    if (f[0] == 0xd0) { actions++; action_n = len; memcpy(action, f, len < 64 ? len : 64); return 1; }
    if (f[0] == 0x00) {
        { int i = 28, top = 0; while (i < len) { if (f[i] == 45) top = 1; if (f[i] == 191) top = 2; if (f[i] == 255 && f[i + 2] == 35) top = 3; i += 2 + f[i + 1]; } a->asked = top; if (i != len) { fails++; printf("  FAIL  malformed association request\n"); } if (top > a->limit && a->std) { r[0] = 0x10; r[26] = 1; r[28] = 1; assocs++; put_(r, 30, a->chan, a->rssi); return 1; } }
        int ok = f[28] == 0 && f[29] == strlen(a->ssid) && !memcmp(f + 30, a->ssid, f[29]); assocs++;
        if (!ok && !a->refuses) return 1;                                /* wrong name: some say nothing, some refuse */
        r[0] = 0x10; r[26] = ok ? 0 : 1; r[28] = 1; r[29] = 0xc0; put_(r, 30, a->chan, a->rssi);
        if (ok) { a->joined = !a->pass; if (a->pass) { random_bytes(a->anonce, 32); eapol_out(a, 0x008a, 0, 0); } }
    }
    if ((f[0] & 0x0c) == 0x08) {
        int h = f[0] & 0x80 ? 34 : 32; const u8 *e = f + h; int info = e[5] << 8 | e[6], n = len - h; u8 d[76], c[300], mic[20];
        const u8 *lo = memcmp(a->mac, W.mac, 6) < 0 ? a->mac : W.mac, *hi = lo == a->mac ? W.mac : a->mac;
        if ((info & 0x308) == 0x108) {                                  /* message 2: check it with this network's own password */
            const u8 *n1 = memcmp(a->anonce, e + 17, 32) < 0 ? a->anonce : e + 17, *n2 = n1 == a->anonce ? e + 17 : a->anonce;
            memcpy(d, lo, 6); memcpy(d + 6, hi, 6); memcpy(d + 12, n1, 32); memcpy(d + 44, n2, 32); wpa_pmk(a->pass, (u8 *)a->ssid, strlen(a->ssid), a->pmk);
            wpa_prf(a->pmk, 32, "Pairwise key expansion", d, 76, a->ptk, 48);
            memcpy(c, e, n); memset(c + 81, 0, 16); wpa_hmac_sha1(a->ptk, 16, c, n, mic);
            if (memcmp(mic, e + 81, 16)) return 1;
            { u8 kd[24] = { 0xdd, 22, 0, 0x0f, 0xac, 1, 1, 0 }; memset(kd + 8, 0x55, 16); eapol_out(a, 0x03ca, kd, 24); }
        } else if ((info & 0x308) == 0x308) a->joined = 1;
    }
    return 1;
}
static AP *add(const char *ssid, int hide, int chan, int rssi, const char *pass) { AP *a = &ap[nap]; memset(a, 0, sizeof *a); a->ssid = ssid; a->hide = hide; a->chan = chan; a->rssi = rssi; a->pass = pass; a->mac[0] = 2; a->mac[5] = ++nap; return a; }
static void fresh(void) { if (W.state) disconnect(); nap = 0; nbss = 0; fh = ft = 0; have_cfg = 0; memset(&S, 0, sizeof S); auths = assocs = tried_names = 0; next_try = 0; backoff = 30000; }
static int cmd(const char *l0, const char *l1, const char *keys, const char *line) {
    static char b[200]; char *v[16]; int n = 0; char *p;
    lines_[0] = l0; lines_[1] = l1; lines_[2] = 0; nline = 0; keys_ = keys; scrn = 0; scr_[0] = 0; strcpy(b, line);
    for (p = strtok(b, " "); p; p = strtok(0, " ")) v[n++] = p;
    n = c_wifi(n, v); if (getenv("V")) printf("%s", scr_); return n;
}
static void ok(int c, const char *what) { printf(c ? "  ok    %s\n" : "  FAIL  %s\n", what); if (!c) { fails++; printf("%s\n--- log\n%.*s\n", scr_, wln > 1500 ? 1500 : wln, wl + (wln > 1500 ? wln - 1500 : 0)); } }
#define SAID(x) (strstr(scr_, x) != 0)
/* a data frame from the access point: number seq of TID 0, which carries the number v. fmt: a piece of a frame with several in it */
static void data_(AP *a, int seq, u32 v, int fmt) {
    u8 f[100], *b; int n = 26; memset(f, 0, sizeof f); f[0] = 0x88; f[1] = 0x02 | (a->pass ? 0x40 : 0); memcpy(f + 4, W.mac, 6); memcpy(f + 10, a->mac, 6); memcpy(f + 16, a->mac, 6); f[22] = seq << 4; f[23] = seq >> 4;
    if (fmt) { f[24] = 0x80; n += 2; memcpy(f + n, W.mac, 6); memcpy(f + n + 6, a->mac, 6); f[n + 13] = 12; n += 14; }
    memcpy(f + n, "\xaa\xaa\x03\x00\x00\x00\x08\x00", 8); memcpy(f + n + 8, &v, 4); n += 12; b = fq[fh].b; put_(f, n, a->chan, a->rssi); if (a->pass) *(u32 *)(b + 4) |= 4u << 16; *(u32 *)(b + 16) = fmt; rx_poll();
}
static int got_(u32 *v) { u8 e[1600]; int n = w_recv(0, e, sizeof e); if (n) memcpy(v, e + 14, 4); return n; }
static void act_(AP *a, const u8 *body, int n) { u8 f[64]; memset(f, 0, sizeof f); f[0] = 0xd0; memcpy(f + 4, W.mac, 6); memcpy(f + 10, a->mac, 6); memcpy(f + 16, a->mac, 6); memcpy(f + 24, body, n); put_(f, 24 + n, a->chan, a->rssi); rx_poll(); ba_tick(); }
static void ba_in(AP *a, int size, int seq) { u8 b[9] = { 3, 0, 7 }; put16(b + 3, 3 | size << 6); put16(b + 7, seq << 4); act_(a, b, 9); }
static void fast(void) {
    AP *a; u8 *t; u32 v; int i, k, bad, lost, n; const char *names[] = { "old", "802.11n", "802.11ac", "802.11ax" };
    fresh(); a = add("Rask", SHOWN, 100, -30, "hemmelig123"); a->std = a->limit = 3; ntold = he_seen = 0; cmd(0, 0, "hemmelig123\n", "wifi connect Rask");
    ok(W.state == 3 && a->joined && a->asked == 3 && W.he && W.width == 2, "802.11ax, 80 MHz: joined");
    ok(rlm_bw == 2 && rlm_mid == 106 && he_seen, "the firmware is told about the wide channel (100, around 106) and ax");
    t = tag_(10, 0); ok(t && t[8] == 0xfa && t[9] == 0xff && (t = tag_(14, 0)) && t[20] == 0xfa && t[10] == 2 && t[18] == 2 && (t = tag_(0x19, 0)) && t[22] == 0xfa && t[21] == 2 && (t = tag_(3, 1)) && t[4] == 1, "and about what the access point can do: ac, ax, two streams");
    ba_in(a, 256, 4090); t = tag_(8, 1); ok(actions && action[24] == 3 && action[25] == 1 && action[26] == 7 && !action[27] && !action[28] && (action[29] | action[30] << 8) >> 6 == 256 && t && t[5] == 2 && t[22] == 1 && !memcmp(t + 14, a->mac, 6) && (t = tag_(6, 0)) && t[5] == 2 && t[7] == 1 && *(u16 *)(t + 8) == 4090 && *(u16 *)(t + 10) == 256, "block ack: agreed on 256 frames");
    while (got_(&v)); data_(a, 4090, 1, 0); data_(a, 4092, 3, 0); data_(a, 4093, 4, 0); ok(got_(&v) && v == 1 && !rb[0].part && pq_n == 0, "a missing frame holds back what follows"); data_(a, 4091, 2, 0);
    ok(got_(&v) && v == 2 && got_(&v) && v == 3 && got_(&v) && v == 4 && !got_(&v), "until it is there");
    data_(a, 4094, 5, 3); data_(a, 4094, 6, 2); data_(a, 4094, 7, 1); data_(a, 0, 9, 3); data_(a, 0, 10, 1); data_(a, 4095, 8, 0); for (i = 5, bad = 0; i <= 10; i++) bad += !got_(&v) || v != i; ok(!bad && !got_(&v), "frames with several in them, over the end of the numbers");
    data_(a, 0, 99, 0); ok(!got_(&v), "a repeated one is dropped"); data_(a, 5, 11, 0); ok(!got_(&v), "not waited for for ever:"); us += 200000; ok(got_(&v) && v == 11, "a lost frame costs a moment"); 
    /* many, mixed up and with losses: in order, none twice, and nothing leaks */
    { static int ord[6000]; static u8 dropped[6000]; int s0 = 6; u32 last = 0, sum = 0, want = 0; srand(5); bad = 0; for (i = 0; i < 6000; i++) ord[i] = i, dropped[i] = rand() % 200 == 0;
      for (i = 0; i + 60 < 6000; i += 60) for (k = 0; k < 40; k++) { int x = i + rand() % 60, y = i + rand() % 60, z = ord[x]; ord[x] = ord[y]; ord[y] = z; }
      for (i = 0; i < 6000; i++) { if (!dropped[ord[i]]) { data_(a, (s0 + ord[i]) & 0xfff, 1000 + ord[i], 0); want++; if (i % 50 == 0) data_(a, (s0 + ord[i]) & 0xfff, 1000 + ord[i], 0); } while (got_(&v)) { if (v <= last) bad++; last = v; sum++; } }
      us += 300000; for (i = 0; i < 300; i++) while (got_(&v)) { if (v <= last) bad++; last = v; sum++; } n = nfree; ok(!bad && sum == want && n == NBUF, "6000 frames, mixed up, some lost, some twice: all in order, once"); if (sum != want) printf("        %u of %u, %d in disorder, %d of %d buffers free\n", sum, want, bad, n, NBUF); }
    { u8 e[100]; memset(e, 0, 100); for (i = 0; i < 10; i++) w_send(0, e, 100); us += 2000000; actions = 0; ba_tick(); ok(actions == 1 && action[25] == 0 && tx_ba == 1, "asks for block ack the other way"); { u8 b[9] = { 3, 1, action[26], 0, 0 }; put16(b + 5, 3 | 64 << 6); ntold = 0; act_(a, b, 9); } t = tag_(8, 1); ok(tx_ba == 2 && t && t[5] == 1 && t[10] == 1 && t[12] == 64, "and uses it"); }
    { u8 b[6] = { 3, 2, 0, 0x08, 39, 0 }; act_(a, b, 6); ok(!rb[0].on, "the access point may end it"); }
    cmd(0, 0, "", "wifi"); ok(SAID("802.11ax") && SAID("80 MHz"), "wifi shows it");
    for (i = 2; i >= 1; i--) { char w[80]; fresh(); a = add("Rask", SHOWN, 100, -30, "hemmelig123"); a->mac[4] = i; a->std = 3; a->limit = i; cmd(0, 0, "hemmelig123\n", "wifi connect Rask"); sprintf(w, "refuses ax%s: joined with %s", i == 1 ? " and ac" : "", names[i]); ok(W.state == 3 && a->joined && a->asked == i, w); }
    fresh(); a = add("Rask", SHOWN, 100, -30, "hemmelig123"); a->mac[4] = 9; a->std = a->limit = 3; cmd(0, 0, "", "wifi standard n"); cmd(0, 0, "hemmelig123\n", "wifi connect Rask"); ok(W.state == 3 && a->asked == 1 && W.width == 1 && W.center == 102 && strstr(cfg_, "standard=n"), "wifi standard n: no newer than that, 40 MHz"); cmd(0, 0, "", "wifi standard ax");
    fresh(); a = add("Rask", SHOWN, 100, -30, "hemmelig123"); a->mac[4] = 10; a->std = a->limit = 3; cmd(0, 0, "hemmelig123\n", "wifi connect Rask"); offline = 1; ok(W.state == 3 && W.he, "joined with ax again"); for (i = 0; i < 30 && W.state == 3; i++) { us += 1000000; wifi_tick(); } us += 60000000; nbss = 0; wifi_tick(); pump(); offline = 0; ok(W.state == 3 && a->asked == 2, "nothing gets through: the next older one by itself");
    W.rate = 11 | 1 << 7 | 2 << 12 | 8u << 24; { char o[100]; ok(speed(o, 100) == 1200 || (printf("%s\n", o), 0), "the speed is worked out"); }
}
int main(void) {
    static EFI_BS bs; static PCIIO io; AP *a, *b;
    bs.Stall = (void *)stall; BS = &bs; io.MemRead = (void *)memr; io.MemWrite = (void *)memw; pci = &io; W.up = 1; started = 1; memcpy(W.mac, "\x02\xaa\xbb\xcc\xdd\xee", 6);

    fresh(); a = add("Naboen", SHOWN, 1, -50, "naboens passord"); b = add("Hjemme", SHOWN, 6, -60, "hemmelig123");
    cmd(0, 0, "hemmelig123\n", "wifi connect Hjemme"); ok(W.state == 3 && b->joined && !tried_names, "a visible network, WPA2: joined, nothing asked for by name");
    ok(legacy_seen == 0x3fcf, "the card is told all of the access point's speeds (12 of 12)");
    disconnect(); b->joined = 0; auths = assocs = 0; ok(join_saved(1) && b->joined && auths && assocs, "joined again in the same session: authenticates and associates anew");

    fresh(); add("Naboen", SHOWN, 1, -50, "naboens passord"); a = add("Skjult Nett", EMPTY, 11, -60, "hemmelig123");
    cmd("h", "Skjult Nett", "hemmelig123\n", "wifi connect"); ok(W.state == 3 && a->joined && SAID("(hidden)"), "hidden (empty name), chosen with h: found by asking for it, joined, WPA2 handshake done");
    ok(strstr(cfg_, "hidden=1") && !strcmp(W.ssid, "Skjult Nett"), "saved as hidden, with its name");
    cmd(0, 0, "", "wifi"); ok(SAID("Skjult Nett  (hidden)"), "wifi shows it as the saved, hidden network");
    disconnect(); memset(&S, 0, sizeof S); cfg_load(); nbss = 0; tried_names = 0; a->joined = 0; ok(join_saved(1) && a->joined && tried_names == 1, "joined by itself at the next start");
    disconnect(); a->joined = 0; nbss = 0; next_try = 0; wifi_tick(); ok(W.state == 0 && job, "after the connection was lost: joining begins, and nobody has to wait for it"); pump(); ok(W.state == 3 && a->joined && !job, "and again after the connection was lost");
    printf("        %d turns for everything else, held at most %d us\n", turns, (int)most); ok(turns > 3 && most < 5000, "the keys and the screen get their turn all the time");
    disconnect(); a->joined = 0; nbss = 0; next_try = 0; wifi_tick(); fib_run(); cmd(0, 0, "", "wifi on"); ok(W.state == 3 && a->joined && !job && SAID("One moment"), "a wifi command in the middle of that waits until it is done");
    wifi_look(); ok(job && W.state == 3, "listening again, in the background, stays connected"); pump(); ok(!job && W.state == 3, "and ends");

    fresh(); a = add("Skjult Nett", ZEROS, 44, -60, "hemmelig123"); cmd(0, 0, "hemmelig123\n", "wifi connect Skjult Nett"); ok(W.state == 3 && a->joined, "hidden (name sent as zeros), 5 GHz: wifi connect <name>");
    fresh(); a = add("Kj\xc3\xb8kken \xc3\x85", ZEROS, 3, -60, "hemmelig123"); add("x", EMPTY, 4, -40, "abcdefgh1");
    cmd("2", "Kj\xc3\xb8kken \xc3\x85", "hemmelig123\n", "wifi connect"); ok(W.state == 3 && a->joined, "a (hidden) line picked by its number: asks for the name; Norwegian letters");
    fresh(); a = add("Gjest", EMPTY, 6, -60, 0); cmd(0, 0, "", "wifi connect Gjest"); ok(W.state == 3 && a->joined, "hidden and open: no password asked");
    disconnect(); nbss = 0; a->joined = 0; ok(join_saved(1) && a->joined, "and joined by itself later");

    fresh(); b = add("Andre", EMPTY, 100, -40, "noe helt annet"); add("Tredje", EMPTY, 36, -50, "enda et passord")->refuses = 1; a = add("Radar", EMPTY, 100, -70, "hemmelig123");
    cmd(0, 0, "hemmelig123\n", "wifi connect Radar"); ok(W.state == 3 && a->joined && !b->joined, "hidden on a radar channel, where the card may not ask: tried on each hidden network, the right one accepts");
    disconnect(); nbss = 0; a->joined = 0; ok(join_saved(1) && a->joined, "and joined by itself later");

    fresh(); add("Naboen", SHOWN, 1, -50, "naboens passord"); cmd(0, 0, "", "wifi connect Finnes Ikke"); ok(W.state == 0 && SAID("No network called \"Finnes Ikke\" answered") && !have_cfg | !strstr(cfg_, "ssid="), "no such network: says so, saves nothing");
    fresh(); a = add("Skjult", EMPTY, 6, -50, "hemmelig123"); cmd(0, 0, "hemmelig123\n", "wifi connect skjult"); ok(W.state == 0 && SAID("accepted that name"), "a hidden name with the wrong capitals: not joined, says why");
    cmd(0, 0, "feil passord\n", "wifi connect Skjult"); ok(W.state == 0 && !a->joined && SAID("Could not join"), "wrong password: not joined");
    cmd(0, 0, "hemmelig123\n", "wifi connect Skjult"); ok(W.state == 3 && a->joined, "the right password straight after: joined, no restart needed");
    fast();
    printf(fails ? "SOME FAILED\n" : "ALL PASSED\n"); return fails != 0;
}
