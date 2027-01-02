/* The TCP of src/kernel/net.c downloads from a server that is only pretended, over a line with a rate, a delay and losses, in a time that is only pretended. Every byte is looked at.
 *   tests/host/net_test.sh */
#ifndef NETC
#define NETC "../../src/kernel/net.c"
#endif
#include NETC
#include "silden.h"
enum { MAXC = 16, MAXSEG = 90000, QN = 1 << 16 }; static u64 tnow = 1000000; typedef struct { u64 t; int c; u32 seg; int len, fl; } Pk; static Pk q[QN]; static u32 qh, qt; static u64 line; static double rate, loss_; static u32 delay_, seed_; static int buf_;
typedef struct { int st, port, dup; u32 una, nxt, n, high; double cwnd, thr; u64 rto, cut; u32 wnd; int sh; u8 *got, *re; u64 *at; u32 recover; } Srv; static Srv sv[MAXC]; static int nsv, order;      /* of the options in its first answer: what it can last, or how its windows count */
 static u64 total, lost, again_;
static double rnd(void) { seed_ = seed_ * 1664525 + 1013904223; return (seed_ >> 8) / 16777216.0; } static u8 pat(u32 off) { return (u8)(off ^ off >> 8 ^ off >> 16 ^ off * 31 >> 5); }
static void putp(int c, u32 seg, int len, int fl) { double left = line > tnow ? (line - tnow) * rate / 8 : 0; if (left > buf_ || rnd() < loss_) { lost++; return; } if (line < tnow) line = tnow; line += (len + 66) * 8 / rate; q[qt & QN - 1] = (Pk){ line + delay_, c, seg, len, fl }; qt++; }
static void segment(Srv *s, u32 i) { putp(s - sv, i, MSS, 16); s->at[i] = tnow; }
/* as real servers: what is missing behind three later pieces is sent again first, never more on the way than the window of the moment, and that is made smaller once for all losses of one round */
static void more(Srv *s) {
    u32 out = 0, i, top = s->high; for (i = s->una; i < s->nxt; i++) if (!s->got[i] && (i + 3 >= top || s->re[i] && tnow - s->at[i] < delay_ * 2 + 20000)) out++;
    for (i = s->una; i + 3 < top && out * MSS < s->cwnd; i++) if (!s->got[i] && !(s->re[i] && tnow - s->at[i] < delay_ * 2 + 20000)) { if (s->una >= s->recover) s->recover = s->nxt, s->cwnd = s->thr = s->cwnd * .7 < 2 * MSS ? 2 * MSS : s->cwnd * .7; s->re[i] = 1; segment(s, i); again_++; out++; }
    while (s->nxt < s->n && out * MSS < s->cwnd && (s->nxt + 1 - s->una) * MSS <= s->wnd) segment(s, s->nxt++), out++;
}
static int h_send(Nic *n, const u8 *f, int len) {
    const u8 *p = f + 34; int i, c, h = (p[12] >> 4) * 4, o; u32 ack, e; Srv *s = 0; if (f[12] != 8 || f[13] || f[23] != 6) return 1; for (c = 0; c < nsv; c++) if (sv[c].port == (p[0] << 8 | p[1])) s = &sv[c];
    if (p[13] & 2) { if (!s) { s = &sv[nsv++]; s->port = p[0] << 8 | p[1]; s->cwnd = 14600; s->thr = 1e9; s->st = 1; for (o = 20; o + 2 < h; ) { if (p[o] == 1) { o++; continue; } if (!p[o]) break; if (p[o] == 3) s->sh = p[o + 2]; o += p[o + 1]; } } putp(s - sv, 0, 0, 18); return 1; } if (!s) return 1;
    ack = HL(*(u32 *)(p + 8)) - 1; s->wnd = (u32)(p[14] << 8 | p[15]) << s->sh; e = ack / MSS; if (e > s->una) { double k = (double)(e - s->una) * MSS; for (i = s->una; i < (int)e; i++) s->got[i] = 1; s->una = e; if (s->nxt < e) s->nxt = e; s->dup = 0; if (s->una >= s->recover) s->cwnd += s->cwnd < s->thr ? k : k * MSS / s->cwnd; s->rto = tnow + 300000; } else s->dup++;
    for (o = 20; o + 2 < h; ) { if (p[o] == 1) { o++; continue; } if (!p[o]) break; if (p[o] == 5) for (i = 2; i + 8 <= p[o + 1]; i += 8) { u32 a = (HL(*(u32 *)(p + o + i)) - 1 + MSS - 1) / MSS, b = (HL(*(u32 *)(p + o + i + 4)) - 1) / MSS; for (; a < b; a++) { s->got[a] = 1; if (a > s->high) s->high = a; } } o += p[o + 1]; }
    more(s); return 1;
}
static int h_recv(Nic *n, u8 *f, int cap) {
    Pk *k = &q[qh & QN - 1]; u8 *p = f + 34; int i; u32 src = 0x01020304, seq; if (qh == qt || k->t > tnow) return 0; qh++; memset(f, 0, 54); f[12] = 8; f[14] = 0x45; *(u16 *)(f + 16) = H(40 + k->len + (k->fl & 2 ? 12 : 0)); f[22] = 60; f[23] = 6; *(u32 *)(f + 26) = src; *(u32 *)(f + 30) = net.ip; *(u16 *)(f + 24) = H(cfold(csum(f + 14, 20, 0)));
    seq = k->fl & 2 ? 0 : 1 + k->seg * MSS; p[0] = 443 >> 8; p[1] = 443 & 255; p[2] = sv[k->c].port >> 8; p[3] = sv[k->c].port; *(u32 *)(p + 4) = HL(seq); { int j; for (j = 0; j < NSOCK; j++) if (socks[j] && socks[j]->lp == sv[k->c].port) *(u32 *)(p + 8) = HL(socks[j]->nxt); } p[13] = k->fl; p[14] = p[15] = 255; i = 20; if (k->fl & 2) { memcpy(p + 20, order ? "\2\4\5\xb4\1\1\4\2\1\3\3\7" : "\2\4\5\xb4\1\3\3\7\1\1\4\2", 12); i = 32; } p[12] = i / 4 << 4;
    { int l; u32 o = k->seg * MSS; for (l = 0; l < k->len; l++) p[i + l] = pat(o + l); } *(u16 *)(p + 16) = H(cfold(csum(p, i + k->len, pseudo(src, net.ip, 6, i + k->len)))); return 34 + i + k->len;
}
static int yes(Nic *n) { return 1; } static Nic nic = { "test", "test", { 2 }, 0, h_send, h_recv, yes, yes }; Sys sys;
static void srv_time(void) { int c; for (c = 0; c < nsv; c++) { Srv *s = &sv[c]; if (s->una < s->nxt && tnow > s->rto) { u32 i; for (i = s->una; i < s->nxt; i++) s->got[i] = s->re[i] = 0, s->at[i] = 0; s->high = s->recover = 0; s->nxt = s->una; s->thr = s->cwnd / 2 < 2 * MSS ? 2 * MSS : s->cwnd / 2; s->cwnd = 14600; s->rto = tnow + 300000; again_++; more(s); } } }
u64 ticks_ms(void) { return tnow / 1000; } u64 ticks_us(void) { return tnow; } u64 rdtsc_(void) { return tnow * 4000; } void cpuid_(u32 l, u32 *o) { memset(o, 0, 16); } void drowse(int us) { tnow += us; } void check_break(void) {} void klog(const char *f, ...) {}
int fib_on(void) { return 0; } int fib_cancelled(void) { return 0; } void fib_poke(void) {} void fib_rest(u64 t) {} void fib_sleep(u64 t) {} int fw_out(int p, u32 d, const u8 *x, int n) { return 1; } int fw_in(int p, u32 s, const u8 *x, int n) { return 1; } int fw_ask(int p, u32 ip, int port, char *w, int n) { return 1; } void fw_home_end(u32 a, int b, int c) {} int fw_home(u32 a, int b, int c) { return 1; }
/* what has nothing to do with it */
char *read_file(const char *p, size_t *n) { return 0; } int write_file(const char *p, const void *d, size_t n) { return 1; } int remove_path(const char *p) { return 1; } void set_status(int c, const char *f, ...) {} int device_off(const char *w) { return 0; } Nic *rtl_nic(int *w) { return 0; } int rtl_again(void) { return 0; }
int vm_net_in(const u8 *a, const u8 *b, int n) { return 0; } int lxnet_udp(u32 a, int b, int c, const u8 *d, int n) { return 0; } int lxnet_open(void) { return 0; } int lxnet_busy(void) { return 0; } void lxnet_pump(void) {} void fw_arp(u32 a) {} void fw_other(void) {} void fw_stray(int a, u32 b, int c) {} void nic_connect(void) {} Nic *nic_find(void) { return 0; } void nic_report(void) {} Nic *nic_wifi(void) { return 0; } int probe_arp(u32 a, const u8 *m) { return 0; }
int probe_in(int a, u32 b, const u8 *c, int d, int e) { return 0; } void probe_tick(void) {} void sleep_ms(int n) {} int stricmp(const char *a, const char *b) { return strcmp(a, b); } int testlink_busy(void) { return 0; } void wifi_gone(const char *w) {} int wifi_link(char *o, int n, int *p) { return 0; } void wifi_tick(void) {} void rtl_say(void) {}
static int run(int conns, int mbit, int ms, double loss, double *out) {
    static u8 b[65536]; Tcp *t[MAXC]; u32 off[MAXC] = { 0 }; int i, c, left = conns, n; u32 segs = (u32)(mbit * 6e6 / 8 / MSS / conns) + 10; u64 t0, end; if (segs > MAXSEG) segs = MAXSEG; memset(sv, 0, sizeof sv); nsv = 0; qh = qt = 0; line = tnow; rate = mbit; loss_ = loss; delay_ = ms * 500; buf_ = 300000; lost = again_ = 0; seed_ = 7;
    for (c = 0; c < conns; c++) { sv[c].got = calloc(1, segs + 9); sv[c].re = calloc(1, segs + 9); sv[c].at = calloc(8, segs + 9); sv[c].n = segs; } t0 = tnow; end = tnow + 120000000; for (c = 0; c < conns; c++) t[c] = tcp_begin(0x01020304, 443);
    while (left && tnow < end) { net_poll(); srv_time(); for (c = 0; c < conns; c++) while (off[c] < segs * MSS && (n = tcp_pull(t[c], b, sizeof b)) > 0) { for (i = 0; i < n; i++) if (b[i] != pat(off[c] + i)) { printf("WRONG byte %u of connection %d\n", off[c] + i, c); return 1; } off[c] += n; if (off[c] == segs * MSS) left--; } tnow += 200; }
    *out = (double)segs * MSS * conns * 8 / (tnow - t0); for (c = 0; c < conns; c++) { tcp_close(t[c]); free(sv[c].got); free(sv[c].re); free(sv[c].at); } if (left) printf("WRONG: %d connections did not come to their end\n", left); return left != 0;
}
int main(void) {
    static const struct { int c, mbit, ms; double loss; } w[] = { { 1, 100, 25, 0 }, { 1, 400, 25, 0 }, { 1, 400, 25, .0005 }, { 8, 400, 25, 0 }, { 8, 400, 25, .0005 }, { 8, 400, 25, .01 }, { 8, 900, 10, 0 }, { 1, 50, 100, .002 } }; int i, bad = 0; double r; sys.mem_total = 32ull << 30; net.nic = &nic; net.state = 2; net.ip = 0x0200000a; net.mask = 0xffffff; net.gw = 0x0100000a; arp_put(net.gw, nic.mac);
    for (i = 0; i < 16; i++) { order = i > 7; if (!(i & 7)) printf("%s\n", order ? "the scale last:" : "the missing pieces last:"); bad |= run(w[i & 7].c, w[i & 7].mbit, w[i & 7].ms, w[i & 7].loss, &r); arp_put(net.gw, nic.mac); printf("%d connections, line %d Mbit/s, %d ms, loss %.2f%%: %.0f Mbit/s\n", w[i & 7].c, w[i & 7].mbit, w[i & 7].ms, w[i & 7].loss * 100, r); } puts(bad ? "FAILED" : "ALL PASSED"); return bad;
}
