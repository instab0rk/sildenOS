/* The firewall. Everything is closed except what is opened here, in both directions:
 *   out  web (tcp 80 and 443), ping, name lookups to the network's own name server, and asking for an address (DHCP)
 *   in   answers to what we asked for ourselves, and ping. Nobody can open a connection to this machine.
 *   Before a call Discord asks its voice server over TCP, encrypted, at one of the other ports for that (2053, 2083, 2087, 2096, 8443): fw_call() lets that one server through, for Discord only.
 *   A call in Discord goes over UDP, to whatever server and port Discord's servers name, and so do games in Steam to Valve's relays and the other players: fw_talk() lets those through that the program itself has written to, in the last minute, and nobody else.
 * A Wren program may also ask devices on the own network, at any port (fw_probe, fw_home). Web pages may not.
 * net.c shows it every packet: fw_out() before one is sent, fw_in() before one is read. The list of open ports is kept in
 * /system/firewall.cfg; without that file the list below counts. Tested by tests/host/firewall_test.c and tests/vm/firewall.py. */
#include "net.h"
#define ICMP 1
#define TCP 6
#define UDP 17
#define NR 64
#define NL 40
typedef struct { u8 proto; u16 lo, hi; u32 ip; } Rule;                       /* ip 0: any address */
static const Rule standard[] = { { TCP, 80, 80, 0 }, { TCP, 443, 443, 0 }, { ICMP, 0, 65535, 0 } };
static Rule rule[NR]; static int nrule = -1, off;                             /* off lasts until the next start */
static struct Hit { u64 t; u32 ip; u16 port, n; u8 proto, in; const char *why; } hits[NL]; static int nhit;   /* the newest first */
static u64 asked_dhcp; static u32 shut_in, shut_out, other, echo_n; static u64 echo_t;

static void defaults(void) { nrule = sizeof standard / sizeof *standard; memcpy(rule, standard, sizeof standard); }
static const char *pname(int p) { return p == TCP ? "tcp" : p == UDP ? "udp" : p == ICMP ? "icmp" : p ? "other" : "arp"; }
static int is_open(int proto, u32 ip, int port) {
    int i; if (nrule < 0) defaults(); if (proto == TCP && port == 22 && net_lan(ip)) return 1;      /* ssh to what hangs on the cable, when that is a network of its own ("cable") */
    for (i = 0; i < nrule; i++) if (rule[i].proto == proto && port >= rule[i].lo && port <= rule[i].hi && (!rule[i].ip || rule[i].ip == ip)) return 1;
    return 0;
}
static int shut(int in, int proto, u32 ip, int port, const char *why) {       /* count it and note it down; the same thing again adds to the same line */
    struct Hit h; int i; if (in) shut_in++; else shut_out++;
    for (i = 0; i < nhit; i++) if (hits[i].in == in && hits[i].proto == proto && hits[i].ip == ip && hits[i].port == port && hits[i].why == why) break;
    if (i < nhit) h = hits[i]; else { if (nhit < NL) nhit++; i = nhit - 1; h.n = 0; h.in = in; h.proto = proto; h.ip = ip; h.port = port; h.why = why; }
    memmove(hits + 1, hits, i * sizeof h); h.t = ticks_ms(); if (h.n < 65535) h.n++; hits[0] = h; return 0;
}
static int P16(const u8 *p) { return p[0] << 8 | p[1]; }
static struct { u32 ip; u16 port, ours; u64 until; } home[32]; static int nhome;       /* connections of programs to devices at home; until 0: still open */
static int is_home(u32 ip, int port, int ours) { int i; for (i = 0; i < 32; i++) if (home[i].ip == ip && ip && home[i].port == port && home[i].ours == ours && (!home[i].until || ticks_ms() < home[i].until)) return 1; return 0; }

/* what Discord and the games in Steam talk with (lxsock.c), each with the port that it did it from. Steam asks a good hundred relays at once which one is near. Never devices on the own network, nor the ports below 1024 */
enum { NTALK = 512 };
static struct { u32 ip; u16 port, ours; u64 until; } talk[NTALK];
static int is_talk(u32 ip, int port, int ours) { int i; for (i = 0; i < NTALK; i++) if (talk[i].ip == ip && talk[i].until > ticks_ms() && talk[i].port == port && talk[i].ours == ours) return 1; return 0; }
int fw_talk(u32 ip, int port, int ours) {
    int i, k = 0, a = ip & 255, b = ip >> 8 & 255; if (off || is_open(UDP, ip, port)) return 1; if (net.state != 2 || !(((ip ^ net.ip) & net.mask)) || net_lan(ip) || port < 1024 || !a || a == 127 || a >= 224 || a == 10 || (a == 192 && b == 168) || (a == 172 && b >> 4 == 1) || (a == 169 && b == 254)) return shut(0, UDP, ip, port, "the port is closed");
    for (i = 0; i < NTALK; i++) { if (talk[i].ip == ip && talk[i].port == port && talk[i].ours == ours) { k = i; break; } if (talk[i].until < talk[k].until) k = i; } talk[k].ip = ip; talk[k].port = port; talk[k].ours = ours; talk[k].until = ticks_ms() + 60000; return 1;
}
static int outside(u32 ip) { int a = ip & 255, b = ip >> 8 & 255; return net.state == 2 && ((ip ^ net.ip) & net.mask) && !net_lan(ip) && a && a != 127 && a < 224 && a != 10 && !(a == 192 && b == 168) && !(a == 172 && b >> 4 == 1) && !(a == 169 && b == 254); }
/* the voice servers that Discord has connected to. Open for two minutes after the last packet to them. lxsock.c asks for Discord's own connections only, and refuses those of other programs by fw_ask() as before */
static struct { u32 ip; u16 port; u64 until; } call_[16];
static int is_call(u32 ip, int port) { int i; for (i = 0; i < 16; i++) if (call_[i].until > ticks_ms() && call_[i].ip == ip && call_[i].port == port) { return i + 1; } return 0; }
int fw_call(u32 ip, int port) {
    int i, k = 0; if (!outside(ip) || (port != 2053 && port != 2083 && port != 2087 && port != 2096 && port != 8443)) return 0;
    if ((i = is_call(ip, port))) k = i - 1; else for (i = 0; i < 16; i++) if (call_[i].until < call_[k].until) k = i; call_[k].ip = ip; call_[k].port = port; call_[k].until = ticks_ms() + 120000; return 1;
}
static int call_goes_on(u32 ip, int port) { int i = is_call(ip, port); if (i) call_[i - 1].until = ticks_ms() + 120000; return i; }
/* "testlink" (testlink.c): its port, and only for the own network */
extern int listening; static int linked(u32 ip, int ours) { return listening && ours == listening && net.state == 2 && ip != net.ip && !((ip ^ net.ip) & net.mask); }
/* may this be sent? p: the TCP, UDP or ICMP part */
int fw_out(int proto, u32 dst, const u8 *p, int len) {
    int port;
    if (proto == UDP && len >= 8 && P16(p) == 68 && P16(p + 2) == 67) { asked_dhcp = ticks_ms() + 1; return 1; }
    if (off) return 1;
    if (proto == ICMP) return is_open(ICMP, dst, 0) ? 1 : shut(0, ICMP, dst, 0, "ping is closed");
    if ((proto != TCP && proto != UDP) || len < 8) return shut(0, proto, dst, 0, "unknown kind of packet");
    port = P16(p + 2);
    if (proto == UDP && ((port == 53 && dst == net.dns) || is_talk(dst, port, P16(p)))) return 1;
    return is_open(proto, dst, port) || (proto == TCP && (call_goes_on(dst, port) || is_home(dst, port, P16(p)) || linked(dst, P16(p)))) ? 1 : shut(0, proto, dst, port, "the port is closed");
}
/* the same question before anything is sent, with the answer in words */
int fw_ask(int proto, u32 ip, int port, char *why, int n) {
    if (off || is_open(proto, ip, port)) return 1;
    shut(0, proto, ip, port, proto == ICMP ? "ping is closed" : "the port is closed");
    if (proto == ICMP) snprintf(why, n, "the firewall blocks ping (firewall allow icmp)");
    else snprintf(why, n, "the firewall blocks port %d (firewall allow %s %d)", port, pname(proto), port);
    return 0;
}
/* May this be read? What passes must still belong to something we asked for: net.c looks for the connection or question
 * and calls fw_stray() when there is none. */
int fw_in(int proto, u32 src, const u8 *p, int len) {
    int a = src & 255, sp, dp;
    if (off) return 1;
    if (proto == UDP && len >= 8 && P16(p + 2) == 68) {                       /* an address is only taken when we have just asked for one */
        if (P16(p) != 67) return shut(1, UDP, src, 68, "not an address server");
        return asked_dhcp && ticks_ms() + 1 - asked_dhcp < 12000 ? 1 : shut(1, UDP, src, 68, "an address nobody asked for");
    }
    if (!net_can(src)) { other++; return 0; }
    if (!src || a == 127 || a >= 224 || src == net.ip) return shut(1, proto, src, 0, "false sender address");
    if (proto == ICMP) {
        int t = len ? p[0] : 255;
        if (!is_open(ICMP, src, 0)) return shut(1, ICMP, src, 0, "ping is closed");
        if (t != 0 && t != 3 && t != 8 && t != 11 && t != 12) return shut(1, ICMP, src, t, "unwanted kind of message");      /* redirects for one */
        if (t == 8) { u64 s = ticks_ms() / 1000; if (s != echo_t) echo_t = s, echo_n = 0; if (++echo_n > 20) return shut(1, ICMP, src, 0, "too many pings"); }
        return 1;
    }
    if ((proto != TCP && proto != UDP) || len < (proto == TCP ? 20 : 8)) return shut(1, proto, src, 0, "unknown kind of packet");
    sp = P16(p); dp = P16(p + 2);
    if (proto == UDP) return (src == net.dns && sp == 53) || is_talk(src, sp, dp) ? 1 : shut(1, UDP, src, dp, "nobody asked for it");
    { int f = p[13] & 63;
      if (!f || (f & 3) == 3 || (f & 6) == 6) return shut(1, TCP, src, dp, "impossible packet (a scan?)");
      if (linked(src, dp)) return 1;
      if ((f & 18) == 2) return shut(1, TCP, src, dp, "tried to connect to us"); }
    return is_open(TCP, src, sp) || is_call(src, sp) || is_home(src, sp, dp) ? 1 : shut(1, TCP, src, dp, "the port is closed");
}
/* May a program's probe (netprobe.c) go there? To the own network yes, and to name and time servers; elsewhere where the port is open anyway */
int fw_probe(int proto, u32 ip, int port) {
    if (off || is_open(proto, ip, proto == ICMP ? 0 : port)) return 1; if (net.state == 2 && ((ip ^ net.ip) & net.mask) == 0) return 1;
    if (proto == UDP && (port == 53 || port == 123 || (port == 5353 && ip == 0xFB0000E0) || (port == 1900 && ip == 0xFAFFFFEF))) return 1; return shut(0, proto, ip, port, "the port is closed");
}
/* A program opens a connection to a device on the own network: only that connection may pass, until a moment after fw_home_end() */
int fw_home(u32 ip, int port, int ours) {
    int i, k; if (net.state != 2 || ((ip ^ net.ip) & net.mask) || ip == net.ip) return 0;
    for (k = 0; k < 32; k++) { i = nhome++ & 31; if (!home[i].ip || (home[i].until && ticks_ms() >= home[i].until)) { home[i].ip = ip; home[i].port = port; home[i].ours = ours; home[i].until = 0; return 1; } }
    return 0;
}
void fw_home_end(u32 ip, int port, int ours) { int i; for (i = 0; i < 32; i++) if (home[i].ip == ip && home[i].port == port && home[i].ours == ours && !home[i].until) home[i].until = ticks_ms() + 5000; }
void fw_stray(int proto, u32 src, int port) { if (!off) shut(1, proto, src, port, "belongs to no connection"); }
void fw_arp(u32 ip) { if (!off) shut(1, 0, ip, 0, ip == net.gw ? "claims to be the router" : "an answer nobody asked for"); }
void fw_other(void) { other++; }                                              /* talk between other machines, and kinds we do not speak (IPv6) */
/* one line for the status panel */
int fw_status(char *o, int n) { if (off) snprintf(o, n, "OFF"); else if (shut_in + shut_out) snprintf(o, n, "on, %u blocked", shut_in + shut_out); else snprintf(o, n, "on"); return !off; }

/* ---- the list: lines like "tcp 443", "udp 5000-5010 192.168.1.4", "icmp" ---- */
static int read_ip(const char *s, u32 *ip) {
    u32 v = 0; int i;
    for (i = 0; i < 4; i++) { char *e; unsigned long x; if (!isdigit((u8)*s)) return 0; x = strtoul(s, &e, 10); if (x > 255 || *e != (i < 3 ? '.' : 0)) return 0; v |= (u32)x << i * 8; s = e + 1; }
    *ip = v; return v != 0;
}
static int read_rule(char **w, int n, Rule *r) {                              /* 0: not understood */
    char *e; unsigned long a, b; memset(r, 0, sizeof *r);
    if (n && !stricmp(w[0], "tcp")) r->proto = TCP, w++, n--; else if (n && !stricmp(w[0], "udp")) r->proto = UDP, w++, n--;
    else if (n && (!stricmp(w[0], "icmp") || !stricmp(w[0], "ping"))) { r->proto = ICMP; r->hi = 65535; return n == 1 || (n == 2 && read_ip(w[1], &r->ip)); }
    else r->proto = TCP;
    if (n < 1 || n > 2 || !isdigit((u8)w[0][0])) return 0;
    a = b = strtoul(w[0], &e, 10); if (*e == '-') { if (!isdigit((u8)e[1])) return 0; b = strtoul(e + 1, &e, 10); }
    if (*e || a < 1 || b > 65535 || a > b) return 0;
    r->lo = (u16)a; r->hi = (u16)b; return n == 1 || read_ip(w[1], &r->ip);
}
static void show(const Rule *r, char *o, int n) {
    int k = r->proto == ICMP ? snprintf(o, n, "icmp") : r->lo == r->hi ? snprintf(o, n, "%s %d", pname(r->proto), r->lo) : snprintf(o, n, "%s %d-%d", pname(r->proto), r->lo, r->hi);
    if (r->ip) snprintf(o + k, n - k, " %d.%d.%d.%d", IP4(r->ip));
}
static int add(const Rule *r) {
    int i; for (i = 0; i < nrule; i++) if (rule[i].proto == r->proto && rule[i].lo <= r->lo && rule[i].hi >= r->hi && (!rule[i].ip || rule[i].ip == r->ip)) return 2;       /* open already */
    if (nrule == NR) return 0; rule[nrule++] = *r; return 1;
}
/* closes r, also out of the middle of a longer row of ports; without an address it closes for all. -1: no room to split a row */
static int cut(const Rule *r) {
    int i, n = 0;
    for (i = 0; i < nrule; i++) {
        Rule o = rule[i]; if (o.proto != r->proto || o.hi < r->lo || o.lo > r->hi || (r->ip && o.ip != r->ip)) continue;
        if (o.lo < r->lo && o.hi > r->hi) { if (nrule == NR) return -1; rule[i].hi = r->lo - 1; o.lo = r->hi + 1; rule[nrule++] = o; }
        else if (o.lo < r->lo) rule[i].hi = r->lo - 1; else if (o.hi > r->hi) rule[i].lo = r->hi + 1;
        else { memmove(rule + i, rule + i + 1, (nrule - i - 1) * sizeof *rule); nrule--; i--; }
        n++;
    }
    return n;
}
void fw_load(void) {                                                          /* a line that cannot be read opens nothing */
    char *t = read_file("/system/firewall.cfg", 0), *p, *e; defaults(); if (!t) return; nrule = 0;
    for (p = t; p && *p; p = e) {
        char *w[4]; int n = 0; Rule r; if ((e = strchr(p, '\n'))) *e++ = 0;
        while (*p && n < 4) { while (*p && isspace((u8)*p)) *p++ = 0; if (!*p) break; w[n++] = p; while (*p && !isspace((u8)*p)) p++; }
        if (n && w[0][0] != '#') { if (n < 4 && read_rule(w, n, &r)) add(&r); else klog("firewall: a line in /system/firewall.cfg was not understood\n"); }
    }
    free(t);
}
static void save(void) {
    char *b = malloc(NR * 48 + 200); int i, n = sprintf(b, "# What the firewall lets out, one a line; change it with the command: firewall\n");
    for (i = 0; i < nrule; i++) { show(rule + i, b + n, 48); n += strlen(b + n); b[n++] = '\n'; }
    if (sys.readonly) printf(T_GW "Read-only disc: this lasts until you restart." T_TEXT "\n");
    else if (!write_file("/system/firewall.cfg", b, n)) printf(T_BAD "Could not save it: this lasts until you restart." T_TEXT "\n");
    free(b);
}
static int usage(void) { printf("usage: firewall                      what is open and what was blocked\n       firewall allow tcp 8080      open a port (also 8000-8100; an address may follow)\n       firewall block tcp 8080      close it again\n       firewall allow | block icmp  ping, both ways\n       firewall reset               back to the standard list\n       firewall off | on            off lasts until the next start\n"); return 1; }
static const char *use(const Rule *r) { return r->proto == ICMP ? "ping, in and out" : r->proto == TCP && r->lo == r->hi && r->lo == 80 ? "web pages, http" : r->proto == TCP && r->lo == r->hi && r->lo == 443 ? "web pages, https" : "opened by you"; }
int firewall_on(void) { return !off; }
int c_firewall(int c, char **v) {
    char s[48]; Rule r; int i, k; if (nrule < 0) defaults();
    if (c > 1 && !strcmp(v[1], "off") && c == 2) { off = 1; printf(T_BAD "The firewall is off" T_TEXT " until the next start or: firewall on\n"); return 0; }
    if (c > 1 && !strcmp(v[1], "on") && c == 2) { off = 0; printf(T_OK "The firewall is on." T_TEXT "\n"); return 0; }
    if (c > 1 && !strcmp(v[1], "reset") && c == 2) { defaults(); save(); printf("The standard list is back.\n"); }
    else if (c > 2 && (!strcmp(v[1], "allow") || !strcmp(v[1], "block"))) {
        if (c > 5 || !read_rule(v + 2, c - 2, &r)) return usage();
        show(&r, s, 48);
        if (v[1][0] == 'a') { k = add(&r); if (!k) { printf(T_BAD "The list is full." T_TEXT "\n"); return 1; } if (k == 2) { printf("%s is open already\n", s); return 0; } printf(T_OK "%s is open now" T_TEXT "\n", s); }
        else { k = cut(&r); if (k < 0) { printf(T_BAD "The list is full." T_TEXT "\n"); return 1; } if (!k && r.ip && is_open(r.proto, r.ip, r.lo)) { printf(T_GW "It is still open for every address." T_TEXT " Close it for all, then allow the addresses you want.\n"); return 1; } if (!k) { printf("%s is closed already\n", s); return 0; } printf(T_OK "%s is closed now" T_TEXT "\n", s); }
        save(); return 0;
    }
    else if (c > 1) return usage();
    printf(T_SUB "%-10s" "%s" T_TEXT "\n\n", "firewall", off ? T_BAD "OFF until the next start" : T_OK "on");
    printf(T_HI "Out, and the answers back in" T_TEXT "\n");
    for (i = 0; i < nrule; i++) { show(rule + i, s, 48); printf("  %-26s" T_SUB "%s" T_TEXT "\n", s, use(rule + i)); }
    printf("  %-26s" T_SUB "names, only to this network's name server" T_TEXT "\n  %-26s" T_SUB "getting an address, only when we ask" T_TEXT "\n  %-26s" T_SUB "calls in Discord, only with who it has written to" T_TEXT "\n  %-26s" T_SUB "the same: the server of the call, encrypted" T_TEXT "\n", "udp 53", "udp 67", "udp 1024-65535", "tcp 2053 ... 8443"); if (lan_wanted()) printf("  %-26s" T_SUB "ssh, only to the network on the cable" T_TEXT "\n", "tcp 22");
    printf(T_HI "In" T_TEXT "\n  %s\n\n", "nothing else: nobody can connect to this machine");
    printf("Blocked: %u in, %u out" T_SUB "   (%u packets between others passed by)" T_TEXT "\n", shut_in, shut_out, other);
    for (i = 0; i < nhit && i < 12; i++) {
        struct Hit *h = hits + i; int a = (int)((ticks_ms() - h->t) / 1000); snprintf(s, 48, "%d.%d.%d.%d", IP4(h->ip));
        printf(T_SUB "  %3d:%02d ago  " T_TEXT "%-3s %-5s %-16s ", a / 60, a % 60, h->in ? "in" : "out", pname(h->proto), s);
        if (h->port) printf("%-6d", h->port); else printf("%-6s", ""); printf(T_SUB "%s", h->why); if (h->n > 1) printf(", %d times", h->n); printf(T_TEXT "\n");
    }
    return 0;
}
