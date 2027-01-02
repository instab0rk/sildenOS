/* TCP/IP: Ethernet, ARP, IPv4, ICMP, UDP, DHCP, DNS and a TCP client. */
#include "net.h"
#include "fiber.h"
int vm_net_in(const u8 *ip, const u8 *p, int len);
#define NSOCK 256
struct Net net; static u64 next_scan, next_dhcp, lease_end; static int tries, in_poll, scanned; static u32 xid;
void net_poll(void);
/* waiting: in a fiber the others get their turn, elsewhere the network is looked after here */
static u32 frames;                                               /* how many have come in */
/* Waiting for the network: a short moment while something comes in, a millisecond of sleep when nothing does */
static void net_idle(int us) { static u32 was; static int none; if (fib_on()) { fib_rest(ticks_ms() + 2); return; } net_poll(); check_break(); none = was == frames ? none + 1 : 0; was = frames; drowse(none > 5 ? 1000 : us); }
/* After unplugging, the firmware frees the driver at once: always check before touching the adapter. */
static int nic_ok(void) {
    if (!net.nic) return 0;
    if (net.nic->alive(net.nic)) return 1;
    klog("NET unplugged\n"); net.nic = 0; net.state = 0; net.ip = 0; strcpy(net.why, "the network adapter was unplugged"); return 0;
}
static u16 H(u16 x) { return x << 8 | x >> 8; }
static u32 HL(u32 x) { return x << 24 | (x & 0xff00) << 8 | (x >> 8 & 0xff00) | x >> 24; }

/* ---- randomness: CPU generator if present, stirred with timer jitter and hashed by the caller ---- */
int rdrand_(u64 *p); asm(".text\n.globl rdrand_\nrdrand_:\n xor %eax,%eax\n .byte 0x48,0x0f,0xc7,0xf2\n jnc 1f\n mov %rdx,(%rcx)\n mov $1,%eax\n1:\n ret\n");
void cpuid_(u32 leaf, u32 *out);
void random_bytes(void *p, int n) {
    static int has = -1; static u64 s; u8 *b = p; u32 c[4]; int i;
    if (has < 0) { cpuid_(1, c); has = c[2] >> 30 & 1; s = rdtsc_(); }
    while (n > 0) { u64 r = 0; if (has) for (i = 0; i < 10 && !rdrand_(&r); i++); s ^= rdtsc_() + r; s ^= s << 13; s ^= s >> 7; s ^= s << 17; r ^= s * 0x9E3779B97F4A7C15ULL; for (i = 0; i < 8 && n > 0; i++, n--) *b++ = (u8)(r >> i * 8); }
}

/* ---- the cable as a second network ---- */
#define CABLE "/system/cable.cfg"
void lxnet_pump(void); int lxnet_busy(void); static int is_wifi(void); static int parse_ip(const char *s, u32 *ip);
static struct { Nic *nic; u8 mac[6]; u32 ip, mask; int up, read; u64 rx, tx, clash; } lan; static int via;      /* via: what is sent just now goes over the cable */
static void lan_read(void) { char *t, *e; u32 v = 0, a[5]; int i; if (lan.read || sys.safemode) return; lan.read = 1; if (!(t = read_file(CABLE, 0))) return; for (e = t, i = 0; i < 5; i++) { a[i] = (u32)strtoul(e, &e, 10); if (*e) e++; } for (i = 0; i < 4; i++) v |= (a[i] & 255) << i * 8; if (v && a[4] >= 8 && a[4] <= 30) lan.ip = v, lan.mask = HL(~0u << (32 - a[4])); free(t); }
int lan_wanted(void) { lan_read(); return lan.ip != 0; }
/* When both networks have the same numbers, the smaller one wins, and of two alike the one with the internet */
int net_lan(u32 ip) { if (!lan.ip || !lan.up || ((ip ^ lan.ip) & lan.mask)) return 0; return net.state != 2 || ((ip ^ net.ip) & net.mask) || HL(lan.mask) > HL(net.mask); }
int net_can(u32 ip) { return net.state == 2 || net_lan(ip); }
u32 net_mine(u32 ip) { return net_lan(ip) ? lan.ip : net.ip; }

/* ---- Ethernet, ARP, IP ---- */
#define NARP 128
static struct { u32 ip; u8 mac[6]; u64 t; } arp[NARP];
int probe_in(int proto, u32 src, const u8 *p, int len, int ttl); int probe_arp(u32 ip, const u8 *mac); void probe_tick(void); static int ttl_ = 64;
static u8 *arp_get(u32 ip) { int i; for (i = 0; i < NARP; i++) if (arp[i].ip == ip && ip) return arp[i].mac; return 0; }
static void arp_put(u32 ip, const u8 *m) {
    int i, o = -1; if (!ip) return;
    for (i = 0; i < NARP; i++) { if (arp[i].ip == ip) { o = i; break; } if (arp[i].ip && (arp[i].ip == net.gw || arp[i].ip == net.dns)) continue; if (o < 0 || arp[i].t < arp[o].t) o = i; }
    arp[o].ip = ip; memcpy(arp[o].mac, m, 6); arp[o].t = ticks_ms();
}
/* Whoever wants to listen in tells the others on a network that he is the router. So: an answer counts only when we have
 * just asked, and only the first one. Somebody who speaks to us first is remembered if he is new and not the router. */
static struct { u32 ip; u64 t; } asked[64]; static int nasked;
static int arp_asked(u32 ip) { int i; for (i = 0; i < 64; i++) if (asked[i].ip == ip && asked[i].t && ticks_ms() - asked[i].t < 3000) return i + 1; return 0; }
static void arp_answer(u32 ip, const u8 *m) { int i = arp_asked(ip); if (!i) { if (!arp_get(ip) || memcmp(arp_get(ip), m, 6)) fw_arp(ip); return; } asked[i - 1].t = 0; arp_put(ip, m); }
static void arp_met(u32 ip, const u8 *m) { if (ip != net.gw && ip != net.dns && ip != net.ip && ip != lan.ip && !arp_get(ip)) arp_put(ip, m); }
static int eth_send(const u8 *dst, int type, u8 *f, int len) { memcpy(f, dst, 6); memcpy(f + 6, via ? lan.mac : net.mac, 6); f[12] = type >> 8; f[13] = type; if (len < 60) memset(f + len, 0, 60 - len), len = 60; if (via) { lan.tx += len; return lan.nic && lan.up ? lan.nic->send(lan.nic, f, len) : 0; } net.tx += len; return nic_ok() ? net.nic->send(net.nic, f, len) : 0; }
static const u8 bcast[6] = { 255, 255, 255, 255, 255, 255 };
static void arp_send(int op, const u8 *to, u32 ip, const u8 *tmac) { u8 f[64]; memset(f, 0, 64); f[15] = 1; f[16] = 8; f[18] = 6; f[19] = 4; f[21] = op; memcpy(f + 22, via ? lan.mac : net.mac, 6); *(u32 *)(f + 28) = via ? lan.ip : net.ip; if (tmac) memcpy(f + 32, tmac, 6); *(u32 *)(f + 38) = ip; eth_send(to, 0x806, f, 42); }
static void arp_ask(u32 ip) { if (arp_asked(ip) && ticks_ms() - asked[arp_asked(ip) - 1].t < 300) return; { int i = arp_asked(ip); i = i ? i - 1 : nasked++ & 63; asked[i].ip = ip; asked[i].t = ticks_ms(); } { int was = via; via = net_lan(ip); arp_send(1, bcast, ip, 0); via = was; } }
static u32 csum(const void *p, int n, u32 s) { const u8 *b = p; for (; n > 1; n -= 2, b += 2) s += b[0] << 8 | b[1]; if (n) s += b[0] << 8; return s; }
static u16 cfold(u32 s) { while (s >> 16) s = (s & 0xffff) + (s >> 16); return (u16)~s; }
static int raw_;                                                 /* a probe, which the firewall has looked at already (netprobe.c) */
/* f has room for 34 header bytes; payload starts at f+34 */
static int ip_send_(u32 dst, int proto_, u8 *f, int plen, int may_wait) {
    static u16 id; int on = via; u8 *ip = f + 14, *m; u32 hop = on || dst == 0xffffffff || ((dst ^ net.ip) & net.mask) == 0 ? dst : net.gw; int i;
    if (!raw_ && !fw_out(proto_, dst, f + 34, plen)) return 0;
    memset(ip, 0, 20); ip[0] = 0x45; *(u16 *)(ip + 2) = H(20 + plen); *(u16 *)(ip + 4) = H(++id); ip[6] = 0x40; ip[8] = ttl_; ip[9] = proto_; *(u32 *)(ip + 12) = on ? lan.ip : net.ip; *(u32 *)(ip + 16) = dst; *(u16 *)(ip + 10) = H(cfold(csum(ip, 20, 0)));
    if (dst == 0xffffffff) return eth_send(bcast, 0x800, f, 34 + plen);
    if ((dst & 0xF0) == 0xE0) { u8 mm[6]; mm[0] = 1; mm[1] = 0; mm[2] = 0x5e; mm[3] = dst >> 8 & 127; mm[4] = dst >> 16; mm[5] = dst >> 24; return eth_send(mm, 0x800, f, 34 + plen); }
    for (i = 0; !(m = arp_get(hop)); i++) { u64 e; if (i == 4) return 0; arp_ask(hop); if (!may_wait) return 0; for (e = ticks_ms() + 400; ticks_ms() < e && !arp_get(hop); ) via = 0, net_idle(500); via = on; }
    for (i = 0; i < NARP; i++) if (arp[i].ip == hop && ticks_ms() - arp[i].t > 60000) { arp_ask(hop); break; }          /* now and then: is that still you? */
    return eth_send(m, 0x800, f, 34 + plen);
}
static int ip_send(u32 dst, int proto_, u8 *f, int plen, int may_wait) { int was = via, r; via = dst != 0xffffffff && net_lan(dst); r = via || net.state == 2 || dst == 0xffffffff || (net.nic && !lan.ip) ? ip_send_(dst, proto_, f, plen, may_wait) : 0; via = was; return r; }
int nat_send(u32 dst, int pr, u8 *f, int len) { return net.state == 2 && ip_send(dst, pr, f, len, 0); }      /* for Linux, with our address; the firewall looks at it as at any other */
static u32 pseudo(u32 a, u32 b, int pr, int len) { u32 s = csum(&a, 4, 0); s = csum(&b, 4, s); return s + pr + len; }
u16 net_sum(const void *p, int n, u32 seed) { return cfold(csum(p, n, seed)); } u32 net_pseudo(u32 a, u32 b, int pr, int len) { return pseudo(a, b, pr, len); } void net_arp(u32 ip) { arp_send(1, bcast, ip, 0); }
int net_raw(u32 dst, int proto, u8 *f, int len, int ttl) { int r; if (net.state != 2) return 0; ttl_ = ttl; raw_ = 1; r = ip_send(dst, proto, f, len, 0); raw_ = 0; ttl_ = 64; return r; }
static int udp_send(u32 dst, int sp, int dp, const void *d, int len, int wait) { u8 f[1600]; if (len > 1472) return 0; *(u16 *)(f + 34) = H(sp); *(u16 *)(f + 36) = H(dp); *(u16 *)(f + 38) = H(8 + len); *(u16 *)(f + 40) = 0; memcpy(f + 42, d, len); { u16 c = cfold(csum(f + 34, 8 + len, pseudo(net_mine(dst), dst, 17, 8 + len))); *(u16 *)(f + 40) = H(c ? c : 0xffff); } return ip_send(dst, 17, f, 8 + len, wait); }

/* ---- DHCP ---- */
static u32 offer_ip, offer_srv;
static void dhcp_send(int type) {
    u8 p[300]; int o = 240; memset(p, 0, 300); p[0] = 1; p[1] = 1; p[2] = 6; *(u32 *)(p + 4) = xid; p[10] = 0x80; memcpy(p + 28, net.mac, 6); *(u32 *)(p + 236) = 0x63538263;
    p[o++] = 53; p[o++] = 1; p[o++] = type; p[o++] = 61; p[o++] = 7; p[o++] = 1; memcpy(p + o, net.mac, 6); o += 6;
    if (type == 3) { p[o++] = 50; p[o++] = 4; *(u32 *)(p + o) = offer_ip; o += 4; if (offer_srv) { p[o++] = 54; p[o++] = 4; *(u32 *)(p + o) = offer_srv; o += 4; } }
    p[o++] = 12; p[o++] = 8; memcpy(p + o, "sildenOS", 8); o += 8; p[o++] = 55; p[o++] = 3; p[o++] = 1; p[o++] = 3; p[o++] = 6; p[o++] = 255;
    { u32 ip = net.ip; net.ip = 0; udp_send(0xffffffff, 68, 67, p, 300, 0); net.ip = ip; }
}
static void dhcp_in(const u8 *p, int n) {
    int o = 240, type = 0; u32 mask = 0, gw = 0, dns = 0, srv = 0, lease = 86400;
    if (n < 244 || p[0] != 2 || *(u32 *)(p + 4) != xid || memcmp(p + 28, net.mac, 6)) return;
    while (o + 1 < n && p[o] != 255) { int l; const u8 *v; if (!p[o]) { o++; continue; } l = p[o + 1]; v = p + o + 2; if (o + 2 + l > n) break; if (l >= 4) { if (p[o] == 1) memcpy(&mask, v, 4); if (p[o] == 3) memcpy(&gw, v, 4); if (p[o] == 6) memcpy(&dns, v, 4); if (p[o] == 54) memcpy(&srv, v, 4); if (p[o] == 51) lease = v[0] << 24 | v[1] << 16 | v[2] << 8 | v[3]; } if (p[o] == 53 && l) type = v[0]; o += 2 + l; }
    if (type == 2 && net.state == 1) { offer_ip = *(u32 *)(p + 16); offer_srv = srv; dhcp_send(3); next_dhcp = ticks_ms() + 2000; }
    else if (type == 5) { net.ip = *(u32 *)(p + 16); net.mask = mask ? mask : 0x00ffffff; net.gw = gw; if (!net.manual_dns) net.dns = dns ? dns : gw; if (net.state != 2) memset(arp, 0, sizeof arp); if (net.state != 2) klog("NET online %d.%d.%d.%d via %s\n", IP4(net.ip), net.nic->kind); net.state = 2; tries = 0; lease_end = ticks_ms() + (lease > 1000000 ? 1000000 : lease) * 1000ULL; offer_srv = srv; offer_ip = net.ip; }
    else if (type == 6) { net.state = 1; net.ip = 0; next_dhcp = 0; }
}

/* ---- DNS ---- */
typedef struct Dq { struct Dq *next; u16 port, id; int len, on_main; u8 buf[1500]; } Dq; static Dq *dqs;               /* the questions that are open */
#define NDC 64
static struct { char host[100]; u32 ip; u64 t; } dc[NDC];
static int parse_ip(const char *s, u32 *ip) { u32 v = 0; int i; for (i = 0; i < 4; i++) { char *e; unsigned long x = strtoul(s, &e, 10); if (e == s || x > 255 || *e != (i < 3 ? '.' : 0)) return 0; v |= x << i * 8; s = e + 1; } *ip = v; return 1; }
static int dns_done(void *a) { return ((Dq *)a)->len > 0; }
static void dq_drop(Dq *d) { Dq **p; for (p = &dqs; *p; p = &(*p)->next) if (*p == d) { *p = d->next; break; } free(d); }
static int dns_in(int port, const u8 *p, int n) { Dq *d; for (d = dqs; d; d = d->next) if (d->port == port && !d->len && n >= 12 && n <= 1500 && p[0] == (d->id & 255) && p[1] == d->id >> 8) { memcpy(d->buf, p, n); d->len = n; return 1; } return 0; }
u32 dns_lookup(const char *host) {
    u8 q[300]; int n = 12, i, t, k; const char *s = host; u32 ip = 0; int r; Dq *d;
    if (parse_ip(host, &ip)) return ip;
    for (i = 0; i < NDC; i++) if (!stricmp(dc[i].host, host) && dc[i].host[0] && ticks_ms() - dc[i].t < 600000) return dc[i].ip;
    if (!net_up(12000)) return 0;
    if (strlen(host) > 250 || !*host) { strcpy(net.why, "bad host name"); return 0; }
    if (!fib_on()) for (d = dqs; d; d = d->next) if (d->on_main) { dq_drop(d); break; }      /* left over from a program that was stopped */
    d = calloc(1, sizeof *d); d->on_main = !fib_on(); d->next = dqs; dqs = d; memset(q, 0, 12); random_bytes(&d->id, 2); q[0] = d->id; q[1] = d->id >> 8; q[2] = 1; q[5] = 1;
    while (*s) { const char *e = strchr(s, '.'); int l = e ? (int)(e - s) : (int)strlen(s); if (l > 63 || !l) { strcpy(net.why, "bad host name"); dq_drop(d); return 0; } q[n++] = l; memcpy(q + n, s, l); n += l; s += l + (e != 0); }
    q[n++] = 0; q[n++] = 0; q[n++] = 1; q[n++] = 0; q[n++] = 1;
    for (t = 0; t < 4; t++) {
        random_bytes(&r, 4); d->len = 0; d->port = 20000 + (r & 0x7fff); udp_send(net.dns, d->port, 53, q, n, 1);
        if (!net_wait(dns_done, d, 1500)) { if (fib_cancelled()) break; continue; }
        { u8 *b = d->buf; int dl = d->len, an = b[6] << 8 | b[7], o = 12; if ((b[3] & 15) == 3) { snprintf(net.why, 100, "there is no site called %.60s", host); dq_drop(d); return 0; }
          while (o < dl && b[o]) { if (b[o] >= 0xC0) { o++; break; } o += b[o] + 1; } o += 5;
          for (k = 0; k < an && o + 12 <= dl; k++) { int l; while (o < dl && b[o]) { if (b[o] >= 0xC0) { o++; break; } o += b[o] + 1; } o++; if (o + 10 > dl) break; l = b[o + 8] << 8 | b[o + 9]; if (b[o + 1] == 1 && l == 4 && o + 14 <= dl) { memcpy(&ip, b + o + 10, 4); break; } o += 10 + l; } }
        dq_drop(d);
        if (ip) { for (i = k = 0; i < NDC; i++) if (dc[i].t < dc[k].t) k = i; strncpy(dc[k].host, host, 99); dc[k].ip = ip; dc[k].t = ticks_ms(); return ip; }
        snprintf(net.why, 100, "%.60s has no IPv4 address", host); return 0;
    }
    dq_drop(d); strcpy(net.why, "the name server does not answer"); return 0;
}

/* ---- TCP ---- */
#define RXB 262144                                                  /* at least so much may be on the way to us; on a PC with much memory four times that: with 25 ms to the other side 256 KB are at most 80 Mbit/s */
static int rxb_(void) { return sys.mem_total > 12ull << 30 ? 4 * RXB : RXB; }
#define TXB 32768
#define MSS 1460
#define NOO 128                                                     /* pieces behind a gap */
struct Tcp { int st, lp, rp; u32 ip, una, nxt, wnd, irs, rcv; u8 *rx; u32 rh, rt; struct { u32 s, e; } oo[NOO]; int noo, sack; u8 *tx; int txn; int fin_in, need_ack, rst, ws, pws; u64 rto, rt_at; int rtx; u32 rxn; };   /* rxn: how large rx is. st: 0 closed 1 syn sent 2 open 3 somebody called us, and has our answer to come */
static Tcp *socks[NSOCK]; static int nsock; static int ping_seq; static u64 ping_at; static int ping_rtt;
static void tcp_seg(Tcp *t, int flags, u32 seq, const u8 *d, int len, int wait) {
    u8 f[1600], *p = f + 34; int h = 20, i; u32 w = t->rxn - 1 - (t->rt - t->rh), most = nsock > 3 ? 98304 : t->rxn;        /* many at once: not more on the way than a Wi-Fi card can hold */
    if (w > most) w = most; if (!(flags & 2)) w >>= t->ws; if (w > 65535) w = 65535;
    *(u16 *)p = H(t->lp); *(u16 *)(p + 2) = H(t->rp); *(u32 *)(p + 4) = HL(seq); *(u32 *)(p + 8) = flags & 16 ? HL(t->rcv) : 0; p[13] = flags; *(u16 *)(p + 14) = H((u16)w); *(u32 *)(p + 16) = 0;
    if (flags & 2) { p[20] = 2; p[21] = 4; p[22] = MSS >> 8; p[23] = MSS & 255; p[24] = 1; p[25] = 3; p[26] = 3; p[27] = 5; p[28] = 1; p[29] = 1; p[30] = 4; p[31] = 2; h = 32; }        /* windows count in thirty-twos, and we can say which pieces are missing, if the other side can do that too */
    else if (t->noo && t->sack && !len) { int k = t->noo > 3 ? 3 : t->noo; p[20] = p[21] = 1; p[22] = 5; p[23] = 2 + 8 * k; for (i = 0; i < k; i++) *(u32 *)(p + 24 + 8 * i) = HL(t->oo[i].s), *(u32 *)(p + 28 + 8 * i) = HL(t->oo[i].e); h = 24 + 8 * k; }
    p[12] = h / 4 << 4; if (len) memcpy(p + h, d, len);
    *(u16 *)(p + 16) = H(cfold(csum(p, h + len, pseudo(net_mine(t->ip), t->ip, 6, h + len)))); t->need_ack = 0;
    if (!ip_send(t->ip, 6, f, h + len, wait) && flags == 16) t->need_ack = 1;                /* the card had no room: once more in a moment */
}
static void tcp_rexmit(Tcp *t) { int o = 0; if (t->st == 1 || t->st == 3) { tcp_seg(t, t->st == 3 ? 18 : 2, t->una, 0, 0, 0); return; } while (o < t->txn) { int l = t->txn - o > MSS ? MSS : t->txn - o; tcp_seg(t, 24, t->una + o, t->tx + o, l, 0); o += l; if (o >= 4 * MSS) break; } }
static void tcp_timers(void) { int i; u64 n = ticks_ms(); for (i = 0; i < NSOCK; i++) { Tcp *t = socks[i]; if (!t) continue; if (t->need_ack && t->st == 2) tcp_seg(t, 16, t->nxt, 0, 0, 0); if ((t->st == 1 || t->st == 3 || t->txn) && n >= t->rt_at) { if (++t->rtx > 8) { t->rst = 1; t->st = 0; continue; } t->rto = t->rto * 2 > 4000 ? 4000 : t->rto * 2; t->rt_at = n + t->rto; tcp_rexmit(t); } } }
static int gone_lately(int port); static Tcp *tcp_new(u32 ip, int rp, int lp);
static void tcp_options(Tcp *t, const u8 *p, int h) { int o = 20; while (o + 1 < h && p[o]) { if (p[o] == 1) { o++; continue; } if (p[o] == 4) t->sack = 1; /* also as the last one, as some servers have it */ if (p[o] == 3 && o + 2 < h) t->ws = 5, t->pws = p[o + 2] > 14 ? 14 : p[o + 2]; if (p[o + 1] < 2) break; o += p[o + 1]; } }
/* Somebody calls us. That is only heard while "testlink" is on (testlink.c): at its port, from the own network (fw_in() has looked), and three at a time */
int listening; static Tcp *calls[3];
static void tcp_call(u32 src, const u8 *p, int h, u32 seq) {
    int i, k = -1; Tcp *t; for (i = 0; i < 3; i++) { if (calls[i] && calls[i]->st != 2 && calls[i]->st != 3) tcp_close(calls[i]), calls[i] = 0; if (!calls[i]) k = i; } if (k < 0 || !(t = tcp_new(src, p[0] << 8 | p[1], listening))) return;
    t->st = 3; t->rcv = seq + 1; tcp_options(t, p, h); calls[k] = t; tcp_seg(t, 18, t->una, 0, 0, 0);
}
Tcp *tcp_accept(void) { int i; Tcp *t; for (i = 0; i < 3; i++) if ((t = calls[i]) && t->st != 3) { calls[i] = 0; return t; } return 0; }      /* the next one that is through; 0: nobody */
u32 tcp_from(Tcp *t) { return t->ip; }
static void tcp_in(u32 src, const u8 *p, int n) {
    int i, h, len, fl; u32 seq, ack; Tcp *t = 0;
    if (n < 20) return; h = (p[12] >> 4) * 4; if (h < 20 || h > n) return;
    for (i = 0; i < NSOCK; i++) if (socks[i] && socks[i]->st && socks[i]->ip == src && socks[i]->rp == (p[0] << 8 | p[1]) && socks[i]->lp == (p[2] << 8 | p[3])) t = socks[i];
    if (!t) { int lp = p[2] << 8 | p[3]; if (listening && lp == listening && (p[13] & 63) == 2) { tcp_call(src, p, h, HL(*(u32 *)(p + 4))); return; } if (!gone_lately(lp)) fw_stray(6, src, lp); return; }
    seq = HL(*(u32 *)(p + 4)); ack = HL(*(u32 *)(p + 8)); fl = p[13]; len = n - h; t->wnd = (u32)(p[14] << 8 | p[15]) << (p[13] & 2 ? 0 : t->pws);
    if (t->st == 1) { if ((fl & 16) && ack != t->nxt) return; if (fl & 4) { t->rst = 1; t->st = 0; return; } if ((fl & 18) != 18) return; t->rcv = seq + 1; t->una = ack; t->st = 2; tcp_options(t, p, h); t->rtx = 0; t->rto = 300; t->need_ack = 1; return; }
    if (t->st == 3) { if (fl & 4) { if (seq == t->rcv) t->rst = 1, t->st = 0; return; } if (fl & 2) { tcp_seg(t, 18, t->una, 0, 0, 0); return; } if (!(fl & 16) || ack != t->nxt) return; t->una = ack; t->st = 2; t->rtx = 0; t->rto = 300; }
    if (fl & 4) { if ((i32)(seq - t->rcv) >= 0 && (i32)(seq - t->rcv) < 65536) { t->rst = 1; t->st = 0; } return; }
    if (fl & 16) { i32 a = (i32)(ack - t->una); if (a > 0 && (i32)(ack - t->nxt) <= 0) { if (a > t->txn) a = t->txn; memmove(t->tx, t->tx + a, t->txn - a); t->txn -= a; t->una = ack; t->rtx = 0; t->rto = 300; t->rt_at = ticks_ms() + t->rto; } }
    if (!len && (i32)(seq - t->rcv) < 0) t->need_ack = 1;                                  /* "are you still there, is there room again?" */
    if (len > 0) {
        i32 off = (i32)(seq - t->rcv); const u8 *d = p + h; u32 room;
        t->need_ack = 1;
        if (off < 0) { if (off + len <= 0) return; d -= off; len += off; off = 0; if (fl & 1) ; }
        room = t->rxn - 1 - (t->rt - t->rh); if ((u32)(off + len) > room) { if ((u32)off >= room) return; len = room - off; fl &= ~1; }
        for (i = 0; i < len; ) { u32 at = (t->rt + off + i) % t->rxn; int c = t->rxn - at < (u32)(len - i) ? t->rxn - at : len - i; memcpy(t->rx + at, d + i, c); i += c; }
        if (off == 0) { t->rcv += len; t->rt += len; for (i = 0; i < t->noo; ) if ((i32)(t->oo[i].s - t->rcv) <= 0) { if ((i32)(t->oo[i].e - t->rcv) > 0) { t->rt += t->oo[i].e - t->rcv; t->rcv = t->oo[i].e; } t->oo[i] = t->oo[--t->noo]; i = 0; } else i++; if (t->noo) { tcp_seg(t, 16, t->nxt, 0, 0, 0); } }
        else {                                                     /* something got lost: keep this piece and ask again */
            u32 s = t->rcv + off, e = s + len; if (t->noo == NOO) { for (i = 0; i < NOO && !((i32)(s - t->oo[i].e) <= 0 && (i32)(e - t->oo[i].s) >= 0); i++); if (i == NOO) { tcp_seg(t, 16, t->nxt, 0, 0, 0); return; } }      /* no room: this one does not count. One that we said we have must never be dropped: the other side does not send it again */
            for (i = 0; i < t->noo; ) if ((i32)(s - t->oo[i].e) <= 0 && (i32)(e - t->oo[i].s) >= 0) { if ((i32)(t->oo[i].s - s) < 0) s = t->oo[i].s; if ((i32)(t->oo[i].e - e) > 0) e = t->oo[i].e; memmove(t->oo + i, t->oo + i + 1, (t->noo - i - 1) * sizeof *t->oo); t->noo--; } else i++;
            memmove(t->oo + 1, t->oo, t->noo * sizeof *t->oo); t->oo[0].s = s; t->oo[0].e = e; t->noo++;      /* the newest first */
            tcp_seg(t, 16, t->nxt, 0, 0, 0); return;
        }
    }
    if ((fl & 1) && !t->fin_in && (i32)(seq + (n - h) - t->rcv) == 0) { t->rcv++; t->fin_in = 1; t->need_ack = 1; }
}

int lxnet_udp(u32 src, int sp, int port, const u8 *p, int len), lxnet_open(void), lxnet_busy(void); void lxnet_pump(void);      /* lxsock.c */

/* ---- receive ---- */
static void rx_frame(u8 *f, int n) {
    int type = f[12] << 8 | f[13], h, len; u8 *ip = f + 14, *p; u32 src, dst, me = via ? lan.ip : net.ip, mask = via ? lan.mask : net.mask;
    if (via) lan.rx += n; else net.rx += n;
    if (type == 0x806 && n >= 42) { u32 s = *(u32 *)(f + 28), t = *(u32 *)(f + 38); if (via ? !net_lan(s) : s && net_lan(s)) return; if (via && s == lan.ip && memcmp(f + 22, lan.mac, 6)) { if (!lan.clash || ticks_ms() - lan.clash > 60000) klog("cable: another device has our address too\n"), set_status(C_GW, "Another device on the cable has the address of this PC too: choose another one with cable <address>/24"); lan.clash = ticks_ms(); return; } if (t != me || !t) return; if (f[21] == 2) { if (!probe_arp(s, f + 22) || arp_asked(s)) arp_answer(s, f + 22); } else if (f[21] == 1) { if (((s ^ me) & mask) == 0) arp_met(s, f + 22); arp_send(2, f + 22, s, f + 22); } return; }
    if (type != 0x800 || n < 34 || ip[0] >> 4 != 4) { fw_other(); return; }
    h = (ip[0] & 15) * 4; len = ip[2] << 8 | ip[3]; if (h < 20 || len < h || len > n - 14 || cfold(csum(ip, h, 0)) || (ip[6] & 0x3f) || ip[7]) return;
    src = *(u32 *)(ip + 12); dst = *(u32 *)(ip + 16); p = ip + h; len -= h; if (via ? !net_lan(src) || dst != me : net_lan(src)) { fw_other(); return; }      /* who is on one network cannot speak for the other */
    if (net.state == 2 && dst != me && dst != 0xffffffff) { fw_other(); return; }
    if (net.state == 2 && dst == 0xffffffff && !(ip[9] == 17 && len >= 8 && p[2] == 0 && p[3] == 68)) { fw_other(); return; }          /* calls to everybody: only an answer about our address is for us */
    if (ip[9] == 17 && src == net.dns && len >= 8 && p[0] == 0 && p[1] == 53 && lxnet_open() && (p[4] << 8 | p[5]) >= 8 && (p[4] << 8 | p[5]) <= len && lxnet_udp(0, 53, p[2] << 8 | p[3], p + 8, (p[4] << 8 | p[5]) - 8)) return;      /* to a program of lx.c */
    if (vm_net_in(ip, p, len)) return;                            /* an answer to Linux (vmdev.c), which only gets answers */
    if (ip[9] == 17 && src == net.dns && len >= 8 && (p[2] << 8 | p[3]) < 61000 ? 0 : probe_in(ip[9], src, p, len, ip[8])) return;            /* an answer to a Wren program's question */
    if (!fw_in(ip[9], src, p, len)) return;
    if ((via || net.state == 2) && ((src ^ me) & mask) == 0) arp_met(src, f + 6);
    if (ip[9] == 17 && len >= 8) { int ul = p[4] << 8 | p[5], dp = p[2] << 8 | p[3]; if (ul < 8 || ul > len) return; if (dp == 68) dhcp_in(p + 8, ul - 8); else if (src == net.dns && !dns_in(dp, p + 8, ul - 8) && dp < 20000) fw_stray(17, src, dp); else if (src != net.dns) lxnet_udp(src, p[0] << 8 | p[1], dp, p + 8, ul - 8); }
    else if (ip[9] == 6) { if (len >= 20 && cfold(csum(p, len, pseudo(src, dst, 6, len))) == 0) tcp_in(src, p, len); }
    else if (ip[9] == 1 && len >= 8) {
        if (p[0] == 0 && *(u16 *)(p + 4) == H(0x5344) && *(u16 *)(p + 6) == H(ping_seq)) ping_rtt = (int)(ticks_ms() - ping_at);
        else if (p[0] == 8 && dst == me && len < 1500) { u8 r[1600]; memcpy(r + 34, p, len); r[34] = 0; *(u16 *)(r + 36) = 0; *(u16 *)(r + 36) = H(cfold(csum(r + 34, len, 0))); ip_send(src, 1, r, len, 0); }
    }
}
static int lossy;                                                 /* net lossy 20: loses every 20th packet, for tests */
int net_inside(void) { return in_poll; }
void net_poll(void) { static u8 f[2048]; int n, k; if (in_poll || (!nic_ok() && !lan.nic)) return; in_poll = 1; if (lan.nic && lan.up) { int j; for (j = 0; j < 64 && (n = lan.nic->recv(lan.nic, f, 2048)) > 0; j++) if (n >= 14 && !(lossy && rand() % lossy == 0)) via = 1, rx_frame(f, n), via = 0; if (j) frames += j, fib_poke(); } for (k = 0; k < 64 && nic_ok() && (n = net.nic->recv(net.nic, f, 2048)) > 0; k++) if (n >= 14 && !(lossy && rand() % lossy == 0)) rx_frame(f, n); if (k) frames += k, fib_poke(); tcp_timers(); probe_tick(); in_poll = 0; if (lxnet_open()) lxnet_pump(); }

static int is_wifi(void) { return net.nic && !strncmp(net.nic->kind, "MT79", 4); }
static char passed[64]; static u64 taken, link_at;                  /* an adapter that was given up; since when this one is in use, and when it last had a cable in it */
static void nic_take(void) {
    int i; memcpy(net.mac, net.nic->mac, 6); net.state = 1; net.ip = 0; tries = 0; next_dhcp = 0; taken = link_at = ticks_ms(); memset(arp, 0, sizeof arp); random_bytes(&xid, 4); random_bytes(&i, 4); srand(i);
    klog("NET adapter %s (%s) %02x:%02x:%02x:%02x:%02x:%02x\n", net.nic->name, net.nic->kind, net.mac[0], net.mac[1], net.mac[2], net.mac[3], net.mac[4], net.mac[5]);
}
/* A network port without a cable, in a dock or a monitor for example, must not stand in the way of the Wi-Fi: no address after 6 seconds, or no cable for 3, and Wi-Fi takes over */
static void nic_better(u64 t) {
    static u64 last; char name[64]; Nic *w; if (is_wifi() || t - last < 500) return; last = t; if (net.nic->link(net.nic)) link_at = t;
    if (t - link_at < 3000 && (net.state == 2 || t - taken < 6000)) return; snprintf(name, sizeof name, "%s", net.nic->name); if (!(w = nic_wifi())) return;
    strcpy(passed, name); klog("NET %s: %s, Wi-Fi takes over\n", name, t - link_at < 3000 ? "no address" : "no cable"); { void rtl_say(void); rtl_say(); } net.nic = w; nic_take();
}
/* for devices.c: what the network cable goes into (0: nothing, or Wi-Fi is used); and once more from the start, after the cable was switched on or off */
int net_wired(char *o, int n) { if (!net.nic || is_wifi()) return 0; snprintf(o, n, "%s", net.nic->name); return 1; }
void net_again(void) { lan.nic = 0; lan.up = 0; if (net.nic) klog("NET %s is let go\n", net.nic->name); net.nic = 0; net.state = 0; net.ip = 0; strcpy(net.why, "the network cable is switched off: devices"); next_scan = 0; }
int testlink_busy(void);
/* A sign of life over Wi-Fi. An access point forgets who says nothing for some minutes, and need not tell: it goes on answering when asked whether it is there. So the router is asked for its address
 * every 20 seconds, and if it always answered and does not any more, the connection is made anew. */
void wifi_gone(const char *why);
static void alive_(u64 t) {
    static u64 at, seen, put; static u32 who; static int miss, once; u64 heard = 0; int i; if (net.state != 2 || !net.gw || strncmp(net.nic->name, "Wi-Fi", 5)) { who = 0; return; }
    if (who != net.gw || t - seen > 5000) who = net.gw, miss = once = 0, put = 0, at = t + 5000; seen = t; if (t < at) return; for (i = 0; i < NARP; i++) if (arp[i].ip == net.gw) heard = arp[i].t;
    if (put && heard >= put) miss = 0, once = 1; else if (put) miss++; at = t + (miss ? 2000 : 20000); if (miss > 5 && once) { miss = once = 0; put = 0; at = t + 20000; wifi_gone("the router does not answer any more"); return; } put = t; arp_ask(net.gw);
}
/* the cable, when it has an address of its own: is there one, and is somebody at the other end? */
static void lan_tick(u64 t) {
    static u64 last, polled; int w, up, device_off(const char *); Nic *rtl_nic(int *wait); if (!lan_wanted() || !scanned) return;      /* not before nic_connect(): the firmware's drivers start there, and would take the chip away again that we have just set up */
    if (lan.nic && !net.nic && t - polled >= (lxnet_busy() ? 1 : 10)) polled = t, net_poll(); if (t - last < 500) return; last = t;
    if (!lan.nic) { if (device_off("cable") || !(lan.nic = rtl_nic(&w))) return; memcpy(lan.mac, lan.nic->mac, 6); klog("cable: its own network, %d.%d.%d.%d\n", IP4(lan.ip)); if (net.nic && !is_wifi() && !memcmp(net.nic->mac, lan.mac, 6)) { net.nic = 0; net.state = 0; net.ip = 0; next_scan = 0; } }
    up = lan.nic->alive(lan.nic) && lan.nic->link(lan.nic); if (up != lan.up) { int i; lan.up = 1; for (i = 0; i < NARP; i++) if (arp[i].ip && net_lan(arp[i].ip)) arp[i].ip = 0; if ((lan.up = up)) { int was = via; via = 1; arp_send(1, bcast, lan.ip, 0); via = was; } klog("cable: %s\n", up ? "connected" : "nothing at the other end"); } { int rtl_again(void); if (up && rtl_again()) { int was = via; via = 1; arp_send(1, bcast, lan.ip, 0); via = was; } }      /* with the question for our own address: has anybody else got it? */
}
/* cable: the network on the cable. cable 10.0.0.1/24, cable off */
int c_cable(int c, char **v) {
    char b[60], *s; u32 ip; int n = 24, i; void rtl_say(void); lan_read(); if (c > 1 && !strcmp(v[1], "off")) { remove_path(CABLE); if (lan.nic) klog("cable: no network of its own any more\n"); memset(&lan, 0, sizeof lan); lan.read = 1; next_scan = 0; printf("The cable is an ordinary connection again: it asks for an address when the PC starts.\n"); return 0; }
    if (c > 1) { snprintf(b, sizeof b, "%s", v[1]); if ((s = strchr(b, '/'))) *s++ = 0, n = atoi(s); i = parse_ip(b, &ip) ? ip & 255 : 0; if (!i || i == 127 || i >= 224 || n < 8 || n > 30 || !(HL(ip) & ~(~0u << (32 - n))) || (HL(ip) | ~0u << (32 - n)) == ~0u) { printf("usage: cable                 how the network on the cable is\n       cable 10.0.0.1/24     this PC gets that address there, beside Wi-Fi. The others need addresses that begin in the same way\n       cable off             an ordinary connection again\n"); return 1; }
        snprintf(b, sizeof b, "%d.%d.%d.%d/%d\n", IP4(ip), n); if (!write_file(CABLE, b, strlen(b))) { printf(T_BAD "That could not be saved." T_TEXT "\n"); return 1; } { Nic *k = lan.nic; memset(&lan, 0, sizeof lan); lan.read = 1; lan.ip = ip; lan.mask = HL(~0u << (32 - n)); (void)k; } { u64 e = ticks_ms() + 4000; while (!lan.up && ticks_ms() < e) { net_tick(); drowse(2000); } } }
    if (!lan.ip) { printf("The cable has no network of its own. " T_HI "cable 10.0.0.1/24" T_TEXT " gives this PC an address there, beside Wi-Fi.\n"); return 0; } for (n = 0, ip = lan.mask; ip; ip &= ip - 1) n++;
    printf(T_SUB "%-10s" T_TEXT "%d.%d.%d.%d/%d\n" T_SUB "%-10s" "%s" T_TEXT "\n" T_SUB "%-10s" T_TEXT "%d KB in, %d KB out\n", "address", IP4(lan.ip), n, "cable", lan.up ? T_OK "connected" : T_GW "nothing at the other end", "traffic", (int)(lan.rx >> 10), (int)(lan.tx >> 10)); rtl_say();
    if (net.state == 2 && !((lan.ip ^ net.ip) & net.mask) && !(HL(lan.mask) > HL(net.mask))) printf(T_GW "Wi-Fi has the same numbers, so it is always taken first. Choose others for the cable." T_TEXT "\n");
    for (i = 0; i < NARP; i++) if (arp[i].ip && net_lan(arp[i].ip)) printf(T_SUB "%-10s" T_TEXT "%d.%d.%d.%d  %02x:%02x:%02x:%02x:%02x:%02x\n", "heard", IP4(arp[i].ip), arp[i].mac[0], arp[i].mac[1], arp[i].mac[2], arp[i].mac[3], arp[i].mac[4], arp[i].mac[5]); return 0;
}
/* called whenever the system waits for a key: finds adapters, gets an address, notices unplugging */
void net_tick(void) {
    u64 t = ticks_ms(); static u64 lastp;
    if (sys.safemode || in_poll) return;
    wifi_tick(); lan_tick(t);
    if (!net.nic) {
        if (t < next_scan) return;
        if (!scanned) { scanned = 1; nic_connect(); }
        if ((net.nic = nic_find())) nic_take();
        next_scan = ticks_ms() + 3000; return;
    }
    if (!nic_ok()) { memset(arp, 0, sizeof arp); next_scan = t + 1000; return; }
    nic_better(t); alive_(t);
    if (net.state == 1 && t >= next_dhcp) { dhcp_send(1); tries++; next_dhcp = t + (tries < 3 ? 1000 : tries < 8 ? 3000 : 10000); }
    if (net.state == 2 && t + 60000 > lease_end && t >= next_dhcp) { offer_srv = 0; dhcp_send(3); next_dhcp = t + 15000; if (t > lease_end) net.state = 1, net.ip = 0; }
    if (t - lastp >= 10 || lxnet_busy() || testlink_busy()) { net_poll(); lastp = ticks_ms(); }
}
int net_wait(int (*done)(void *), void *a, int ms) { u64 e = ticks_ms() + ms; if (!fib_on()) net_poll(); for (;;) { if (done(a)) return 1; if (ticks_ms() >= e || (!net.nic && !lan.nic) || fib_cancelled()) return 0; net_idle(200); } }
int net_up(int ms) {
    u64 e = ticks_ms() + ms; if (!fib_on()) in_poll = 0;
    while (net.state != 2 && fib_on()) { if (ticks_ms() >= e || fib_cancelled()) { strcpy(net.why, !net.nic ? "no network adapter found (type: net)" : "the network did not hand out an address"); return 0; } fib_sleep(ticks_ms() + 5); }
    while (net.state != 2) { check_break(); net_tick(); if (ticks_ms() >= e) { strcpy(net.why, !net.nic ? "no network adapter found (type: net)" : "the network did not hand out an address"); return 0; } if (!net.nic && ticks_ms() + 1000 < e) next_scan = next_scan > ticks_ms() + 1000 ? ticks_ms() + 1000 : next_scan; drowse(2000); }
    return 1;
}
/* for the top bar: 0 offline, 1 on the way, 2 online; what it goes through, and how strong the Wi-Fi signal is (-1: no Wi-Fi) */
int wifi_link(char *name, int n, int *percent);
int showcase;      /* pictures are being taken that others will see: no names (shot.c) */
int net_link(char *o, int n, int *percent) {
    if (showcase) { snprintf(o, n, "WI-FI"); *percent = 80; return 2; }
    char s[40]; int w = wifi_link(s, sizeof s, percent);
#ifdef NET_TESTWIFI
    w = is_wifi() ? 3 : 1; strcpy(s, "test"); *percent = 80;
#endif
    if (net.nic && !is_wifi() && (net.state == 2 || w < 1)) { *percent = -1; snprintf(o, n, "CABLE"); return net.state; }
    if (w == 3) { snprintf(o, n, "WI-FI %s", s); return net.state == 2 ? 2 : 1; } *percent = -1; snprintf(o, n, w == 1 || w == 2 ? "WI-FI joining" : w < 0 ? "OFFLINE" : "WI-FI not connected"); return w > 0;
}
void net_status(char *o, int n) { if (net.state == 2) snprintf(o, n, "%d.%d.%d.%d", IP4(net.ip)); else strncpy(o, net.state == 1 ? "connecting" : "no adapter", n); }
int net_online(void) { return net.state == 2; }
const char *net_error(void) { return net.why; }

static int syn_done(void *a) { return ((Tcp *)a)->st != 1; }
static u16 gone[64]; static int ngone;                             /* ports closed a moment ago: their last packets are no surprise */
static int gone_lately(int port) { int i; for (i = 0; i < 64; i++) if (gone[i] == port) return 1; return 0; }
void tcp_close(Tcp *t) { int i; if (!t) return; gone[ngone++ & 63] = t->lp; if (!fib_on()) in_poll = 0; if (t->st == 2) tcp_seg(t, 17, t->nxt, 0, 0, 0); fw_home_end(t->ip, t->rp, t->lp); for (i = 0; i < NSOCK; i++) if (socks[i] == t) socks[i] = 0, nsock--; free(t->rx); free(t->tx); free(t); }
static Tcp *open_(const char *host, int port, int home) {
    Tcp *t; int i; static u16 lp; u32 ip = dns_lookup(host), num; home = home && port != 80 && port != 443 && parse_ip(host, &num);
    if (!ip || !net_up(12000)) return 0; home = home && ((ip ^ net.ip) & net.mask) == 0; if (!home && !fw_ask(6, ip, port, net.why, 100)) return 0;
    for (i = 0; i < NSOCK && socks[i]; i++); if (i == NSOCK) { strcpy(net.why, "too many connections"); return 0; }
    if (!lp) random_bytes(&lp, 2); lp = 32768 + (lp + 1) % 28000;
    if (home && !fw_home(ip, port, lp)) { strcpy(net.why, "too many connections at home"); return 0; }
    t = calloc(1, sizeof *t); t->rxn = rxb_(); t->rx = malloc(t->rxn); t->tx = malloc(TXB); t->ip = ip; t->rp = port; t->lp = lp; random_bytes(&t->una, 4); t->nxt = t->una + 1; t->st = 1; t->rto = 500; t->rt_at = ticks_ms() + 500; t->wnd = MSS; socks[i] = t; nsock++;
    tcp_seg(t, 2, t->una, 0, 0, 1); net_wait(syn_done, t, 10000);
    if (t->st != 2) { snprintf(net.why, 100, "%.60s %s", host, t->rst ? "refused the connection" : "does not answer"); t->st = 0; tcp_close(t); return 0; }
    return t;
}
Tcp *tcp_open(const char *host, int port) { return open_(host, port, 0); }
Tcp *tcp_open_home(const char *host, int port) { return open_(host, port, 1); }       /* for a Wren program: also a closed port, when the address is written in numbers and on the own network */
int tcp_send(Tcp *t, const void *d, int len) {
    const u8 *p = d; int left = len; u64 e = ticks_ms() + 30000;
    while (left) {
        int room = (int)(t->wnd < TXB ? t->wnd : TXB) - t->txn, l = left < MSS ? left : MSS;
        if (t->st != 2) return -1;
        if (l > room) { if (room <= 0 || t->txn) { if (ticks_ms() > e || fib_cancelled()) return -1; net_idle(200); continue; } l = room; }
        if (!t->txn) t->rt_at = ticks_ms() + t->rto;
        memcpy(t->tx + t->txn, p, l); t->txn += l; tcp_seg(t, 24, t->nxt, p, l, 1); t->nxt += l; p += l; left -= l; net_poll();
    }
    return len;
}
int tcp_alive(Tcp *t) { return t->st == 2 && !t->fin_in && t->rt == t->rh; }      /* open, and nothing unasked for has come */
static int rx_done(void *a) { Tcp *t = a; return t->rt != t->rh || t->fin_in || t->st != 2; }
/* bytes read; 0 when the other side closed; -1 on error or timeout */
int tcp_recv(Tcp *t, void *d, int cap, int ms) {
    u32 n, before = t->rxn - 1 - (t->rt - t->rh); u8 *o = d; int i;
    if (t->rt == t->rh) net_wait(rx_done, t, ms);
    n = t->rt - t->rh; if (!n) return t->fin_in ? 0 : -1;
    if (n > (u32)cap) n = cap;
    for (i = 0; i < (int)n; ) { u32 at = t->rh % t->rxn; int c = t->rxn - at < n - i ? t->rxn - at : n - i; memcpy(o + i, t->rx + at, c); i += c; t->rh += c; }
    if (before < t->rxn / 8 && t->st == 2) t->need_ack = 1;             /* tell the sender there is room again */
    return (int)n;
}
/* the same for somebody who does not wait: the sockets of the programs of lx.c. State: 1 on its way, 2 open, 0 closed, -1 refused or cut off */
static Tcp *tcp_new(u32 ip, int rp, int lp) { Tcp *t; int i; for (i = 0; i < NSOCK && socks[i]; i++); if (i == NSOCK || !(t = calloc(1, sizeof *t))) return 0; t->rxn = rxb_(); t->rx = malloc(t->rxn); t->tx = malloc(TXB); if (!t->rx || !t->tx) { free(t->rx); free(t->tx); free(t); return 0; } t->ip = ip; t->rp = rp; t->lp = lp; random_bytes(&t->una, 4); t->nxt = t->una + 1; t->rto = 500; t->rt_at = ticks_ms() + 500; t->wnd = MSS; socks[i] = t; nsock++; return t; }
Tcp *tcp_begin(u32 ip, int port) { static u16 lp; Tcp *t; if (!lp) random_bytes(&lp, 2); lp = 32768 + (lp + 1) % 28000; if (!(t = tcp_new(ip, port, lp))) return 0; t->st = 1; tcp_seg(t, 2, t->una, 0, 0, 0); return t; }
int tcp_state(Tcp *t) { return t->st ? t->st : t->rst ? -1 : 0; } int tcp_idle(Tcp *t) { return !t->txn || t->st != 2; } int tcp_ended(Tcp *t) { return t->rt == t->rh && (t->fin_in || t->st != 2); }
int tcp_room(Tcp *t) { int r = (int)(t->wnd < TXB ? t->wnd : TXB) - t->txn; if (t->st != 2) return 0; return r > 0 ? r : !t->txn ? 1 : 0; }
int tcp_push(Tcp *t, const void *d, int n) { const u8 *p = d; int left = n; while (left) { int l = left < MSS ? left : MSS; if (!t->txn) t->rt_at = ticks_ms() + t->rto; memcpy(t->tx + t->txn, p, l); t->txn += l; tcp_seg(t, 24, t->nxt, p, l, 0); t->nxt += l; p += l; left -= l; } return n; }
int tcp_pull(Tcp *t, void *d, int n) { return t->rt == t->rh ? 0 : tcp_recv(t, d, n, 0); }
void tcp_fin(Tcp *t) { if (t->st == 2) tcp_seg(t, 17, t->nxt, 0, 0, 0), t->nxt++; }
int udp_ask(int sp, const void *d, int n) { return udp_send(net.dns, sp, 53, d, n, 0); } int udp_to(u32 ip, int sp, int dp, const void *d, int n) { return udp_send(ip, sp, dp, d, n, 0); }
static int ping_done(void *a) { return ping_rtt >= 0; }
int net_ping(u32 ip, int ms) { u8 f[128]; int i; if (!net_can(ip)) return -1; memset(f + 34, 0, 40); f[34] = 8; *(u16 *)(f + 38) = H(0x5344); *(u16 *)(f + 40) = H(++ping_seq); for (i = 8; i < 40; i++) f[34 + i] = 'a' + i % 26; *(u16 *)(f + 36) = H(cfold(csum(f + 34, 40, 0))); ping_rtt = -1; ping_at = ticks_ms(); if (!ip_send(ip, 1, f, 40, 1)) return -1; net_wait(ping_done, 0, ms); return ping_rtt; }

void net_wake(const u8 *d, int n) { u8 f[200]; if (n > 120) return; if (lan.up) { memcpy(f + 14, d, n); via = 1; eth_send(bcast, 0x842, f, 14 + n); via = 0; } if (net.state != 2) return; memcpy(f + 14, d, n); eth_send(bcast, 0x842, f, 14 + n); }         /* Wake-on-LAN, straight to everybody on the cable */
/* ---- commands ---- */
int c_net(int c, char **v) {
    char s[32];
    if (c > 2 && !strcmp(v[1], "lossy")) { lossy = atoi(v[2]); return 0; }
    if (c > 2 && !strcmp(v[1], "dns")) { u32 ip; if (!strcmp(v[2], "auto")) { net.manual_dns = 0; net.state = net.nic ? 1 : 0; next_dhcp = 0; } else if (parse_ip(v[2], &ip)) net.dns = ip, net.manual_dns = 1; else { printf("usage: net dns <address> | auto\n"); return 1; } memset(dc, 0, sizeof dc); return 0; }
    net_up(5000); net_status(s, 32);
    printf(T_SUB "%-10s" "%s%s" T_TEXT "\n", "state", net.state == 2 ? T_OK : T_GW, net.state == 2 ? "online" : s);
    if (net.nic) printf(T_SUB "%-10s" T_TEXT "%s, %s\n" T_SUB "%-10s" T_TEXT "%02x:%02x:%02x:%02x:%02x:%02x\n", "adapter", net.nic->name, net.nic->kind, "hardware", net.mac[0], net.mac[1], net.mac[2], net.mac[3], net.mac[4], net.mac[5]);
    if (lan.ip) printf(T_SUB "%-10s" T_TEXT "%d.%d.%d.%d on the cable, %s (" T_HI "cable" T_TEXT ")\n", "beside it", IP4(lan.ip), lan.up ? "connected" : "nothing at the other end");
    if (passed[0] && is_wifi()) printf(T_SUB "%-10s" T_TEXT "%s: nothing answers there, so Wi-Fi is used\n", "left out", passed);
    if (net.state == 2) printf(T_SUB "%-10s" T_TEXT "%d.%d.%d.%d\n" T_SUB "%-10s" T_TEXT "%d.%d.%d.%d\n" T_SUB "%-10s" T_TEXT "%d.%d.%d.%d\n" T_SUB "%-10s" T_TEXT "%d KB in, %d KB out\n", "address", IP4(net.ip), "gateway", IP4(net.gw), "dns", IP4(net.dns), "traffic", (int)(net.rx >> 10), (int)(net.tx >> 10));
    if (net.state != 2 || c > 1) {
        printf("\nHardware:\n"); nic_report();
        if (net.state != 2) printf("\nTo get online: connect an Android phone with a USB cable and turn on " T_HI "USB tethering" T_TEXT " (USB-internettdeling)\nin its hotspot settings, or plug in a USB network adapter. It connects by itself within a few seconds.\n");
    }
    return net.state != 2;
}
int c_ping(int c, char **v) { u32 ip; int i, r, ok = 0; if (c < 2) { printf("usage: ping <host>\n"); return 1; } if (!(ip = dns_lookup(v[1])) || !net_up(8000) || !fw_ask(1, ip, 0, net.why, 100)) { printf(T_BAD "%s" T_TEXT "\n", net.why); return 1; } for (i = 0; i < 4; i++) { r = net_ping(ip, 2000); if (r < 0) printf("%d.%d.%d.%d  no answer\n", IP4(ip)); else printf("%d.%d.%d.%d  %d ms\n", IP4(ip), r), ok++; if (i < 3) sleep_ms(600); } printf("%d of 4 answered\n", ok); return !ok; }
int c_dns(int c, char **v) { u32 ip; if (c < 2) { printf("usage: dns <host>\n"); return 1; } if (!(ip = dns_lookup(v[1]))) { printf(T_BAD "%s" T_TEXT "\n", net.why); return 1; } printf("%s  %d.%d.%d.%d\n", v[1], IP4(ip)); return 0; }
