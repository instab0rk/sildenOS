/* The rules of the firewall (src/kernel/firewall.c), with made-up packets. Run by tests/host/firewall_test.sh */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <ctype.h>
#include <stdarg.h>
#define NET_H
typedef unsigned char u8; typedef unsigned short u16; typedef unsigned int u32; typedef unsigned long long u64;
#define T_SUB ""
#define T_HI ""
#define T_TEXT ""
#define T_OK ""
#define T_BAD ""
#define T_GW ""
int net_lan(u32 ip), net_can(u32 ip), lan_wanted(void);
#define IP4(a) (int)((a) & 255), (int)((a) >> 8 & 255), (int)((a) >> 16 & 255), (int)((a) >> 24)
#define stricmp strcasecmp
#define printf quiet
struct { u32 ip, dns, gw, mask; int state; } net; struct { int readonly; } sys; static u64 now = 5000; static char *cfg; static char said[4000];
static int quiet(const char *f, ...) { va_list a; int n = strlen(said), k; va_start(a, f); k = vsnprintf(said + n, sizeof said - n, f, a); va_end(a); if (strlen(said) > 3500) said[0] = 0; return k; }
u64 ticks_ms(void) { return now; } void klog(const char *f, ...) {}
char *read_file(const char *p, size_t *n) { return cfg ? strdup(cfg) : 0; }
int write_file(const char *p, const void *d, size_t n) { free(cfg); cfg = malloc(n + 1); memcpy(cfg, d, n); cfg[n] = 0; return 1; }
int listening;
#include "../../src/kernel/firewall.c"
#undef printf
#define IP(a,b,c,d) ((u32)(a) | (b) << 8 | (c) << 16 | (u32)(d) << 24)
static int bad, all;
#define T(x) do { all++; if (!(x)) { bad++; printf("  FAIL line %d: %s\n", __LINE__, #x); } } while (0)
static u8 pk[64]; static const u8 *P(int s, int d, int flags) { memset(pk, 0, 64); pk[0] = s >> 8; pk[1] = s; pk[2] = d >> 8; pk[3] = d; pk[12] = 0x50; pk[13] = flags; return pk; }
static const u8 *I(int type) { memset(pk, 0, 64); pk[0] = type; return pk; }
static int cmd(const char *l) { char b[200], *v[9]; int c = 0; char *p; strcpy(b, l); said[0] = 0; for (p = strtok(b, " "); p; p = strtok(0, " ")) v[c++] = p; v[c] = 0; return c_firewall(c, v); }
static u32 lan_ip; int net_lan(u32 ip) { return lan_ip && !((ip ^ lan_ip) & 0x00ffffff); } int net_can(u32 ip) { return net.state == 2 || net_lan(ip); } int lan_wanted(void) { return 0; }
int main(void) {
    u32 web = IP(93,184,216,34), dns = IP(192,168,1,1), bad1 = IP(192,168,1,66); int i; char s[100]; net.ip = IP(192,168,1,20); net.dns = dns; net.mask = IP(255,255,255,0); net.state = 2; fw_load();
    /* out */
    T(fw_out(TCP, web, P(40000, 80, 2), 20)); T(fw_out(TCP, web, P(40000, 443, 2), 20));
    for (i = 1; i < 65536; i++) if (i != 80 && i != 443 && fw_out(TCP, web, P(40000, i, 2), 20)) T(!"a tcp port is open");
    for (i = 1; i < 65536; i++) if (fw_out(UDP, web, P(40000, i, 0), 20)) T(!"a udp port is open");
    T(fw_out(UDP, dns, P(30000, 53, 0), 40)); T(!fw_out(UDP, web, P(30000, 53, 0), 40)); T(fw_out(ICMP, web, I(8), 40)); T(fw_out(ICMP, web, I(0), 40)); T(!fw_out(47, web, P(1, 2, 0), 40)); T(!fw_out(TCP, web, pk, 3));
    /* in: answers */
    T(fw_in(TCP, web, P(443, 40000, 18), 20)); T(fw_in(TCP, web, P(443, 40000, 24), 20)); T(fw_in(TCP, web, P(80, 40000, 17), 20)); T(fw_in(TCP, web, P(80, 40000, 4), 20)); T(fw_in(TCP, web, P(80, 40000, 20), 20));
    T(fw_in(UDP, dns, P(53, 30000, 0), 40)); T(!fw_in(UDP, dns, P(5353, 30000, 0), 40)); T(!fw_in(UDP, bad1, P(53, 30000, 0), 40)); T(!fw_in(UDP, bad1, P(1900, 1900, 0), 40));
    /* in: nobody connects to us */
    for (i = 0; i < 65536; i++) if (fw_in(TCP, bad1, P(50000, i, 2), 20) || fw_in(TCP, bad1, P(443, i, 2), 20)) T(!"somebody could connect");
    T(!fw_in(TCP, bad1, P(443, 80, 0), 20)); T(!fw_in(TCP, bad1, P(443, 80, 3), 20)); T(!fw_in(TCP, bad1, P(443, 80, 6), 20)); T(!fw_in(TCP, bad1, P(443, 80, 63), 20)); T(!fw_in(TCP, bad1, P(6000, 40000, 18), 20)); T(!fw_in(TCP, web, P(443, 40000, 18), 19));
    /* false senders */
    T(!fw_in(TCP, 0, P(443, 40000, 18), 20)); T(!fw_in(TCP, IP(127,0,0,1), P(443, 40000, 18), 20)); T(!fw_in(ICMP, IP(224,0,0,1), I(8), 40)); T(!fw_in(ICMP, 0xffffffff, I(8), 40)); T(!fw_in(ICMP, net.ip, I(8), 40));
    /* ping */
    now += 5000; for (i = 0; i < 20; i++) T(fw_in(ICMP, bad1, I(8), 40)); T(!fw_in(ICMP, bad1, I(8), 40)); T(fw_in(ICMP, bad1, I(0), 40)); now += 1000; T(fw_in(ICMP, bad1, I(8), 40)); T(fw_in(ICMP, web, I(3), 40)); T(fw_in(ICMP, web, I(11), 40)); T(!fw_in(ICMP, dns, I(5), 40)); T(!fw_in(ICMP, dns, I(9), 40)); T(!fw_in(ICMP, dns, I(8), 0));
    /* an address: only when we asked */
    T(!fw_in(UDP, bad1, P(67, 68, 0), 300)); T(fw_out(UDP, 0xffffffff, P(68, 67, 0), 300)); T(fw_in(UDP, dns, P(67, 68, 0), 300)); T(!fw_in(UDP, bad1, P(68, 68, 0), 300)); now += 13000; T(!fw_in(UDP, dns, P(67, 68, 0), 300));
    fw_out(UDP, 0xffffffff, P(68, 67, 0), 300); net.state = 1; T(fw_in(UDP, dns, P(67, 68, 0), 300)); T(!fw_in(TCP, web, P(443, 40000, 18), 20)); T(!fw_in(ICMP, web, I(8), 40)); net.state = 2;
    /* a program asks a device at home: that connection and no other */
    /* "testlink": its port, only while it is on, only for the own network */
    T(!fw_in(TCP, bad1, P(50000, 4747, 2), 20)); listening = 4747; T(fw_in(TCP, bad1, P(50000, 4747, 2), 20)); T(fw_in(TCP, bad1, P(50000, 4747, 16), 20)); T(fw_out(TCP, bad1, P(4747, 50000, 18), 20)); T(!fw_in(TCP, bad1, P(50000, 4748, 2), 20)); T(!fw_in(TCP, web, P(50000, 4747, 2), 20)); T(!fw_out(TCP, web, P(4747, 50000, 18), 20)); T(!fw_in(TCP, bad1, P(50000, 4747, 3), 20)); T(!fw_in(UDP, bad1, P(50000, 4747, 0), 20)); listening = 0; T(!fw_in(TCP, bad1, P(50000, 4747, 16), 20)); T(!fw_out(TCP, bad1, P(4747, 50000, 16), 20));
    T(!fw_home(web, 5000, 40000)); T(!fw_home(net.ip, 5000, 40000)); T(!fw_out(TCP, bad1, P(40000, 5000, 2), 20)); T(fw_home(bad1, 5000, 40000));
    T(fw_out(TCP, bad1, P(40000, 5000, 2), 20)); T(fw_in(TCP, bad1, P(5000, 40000, 18), 20)); T(!fw_in(TCP, bad1, P(5000, 40000, 2), 20)); T(!fw_in(TCP, bad1, P(5000, 40001, 18), 20)); T(!fw_in(TCP, bad1, P(5001, 40000, 18), 20)); T(!fw_in(TCP, dns, P(5000, 40000, 18), 20));
    T(!fw_out(TCP, bad1, P(40001, 5000, 2), 20)); T(!fw_out(UDP, bad1, P(40000, 5000, 0), 20)); T(!fw_ask(TCP, bad1, 5000, s, 100)); fw_home_end(bad1, 5000, 40000); T(fw_out(TCP, bad1, P(40000, 5000, 17), 20)); now += 6000; T(!fw_out(TCP, bad1, P(40000, 5000, 24), 20)); T(!fw_in(TCP, bad1, P(5000, 40000, 24), 20));
    for (i = 0; i < 32; i++) T(fw_home(bad1, 7000, 41000 + i)); T(!fw_home(bad1, 7000, 42000)); for (i = 0; i < 32; i++) fw_home_end(bad1, 7000, 41000 + i); now += 6000; T(fw_home(bad1, 7000, 42000)); fw_home_end(bad1, 7000, 42000); now += 6000;
    /* a call: that server and that port, from and to that port of ours, for a minute; never a low port, and nobody at home */
    T(!fw_out(UDP, web, P(40000, 50000, 0), 20)); T(fw_talk(web, 50000, 40000)); T(fw_out(UDP, web, P(40000, 50000, 0), 20)); T(fw_in(UDP, web, P(50000, 40000, 0), 20)); T(!fw_in(UDP, web, P(50001, 40000, 0), 20)); T(!fw_in(UDP, web, P(50000, 40001, 0), 20)); T(!fw_in(UDP, bad1, P(50000, 40000, 0), 20)); T(!fw_in(TCP, web, P(50000, 40000, 2), 20)); T(!fw_out(TCP, web, P(40000, 50000, 2), 20)); T(!fw_out(UDP, web, P(40001, 50000, 0), 20));
    { int j, bad_ = 0; for (j = 0; j < 400; j++) bad_ += !fw_talk(IP(155, 133, 200 + j / 200, 1 + j % 200), 27015 + j % 50, 41000); for (j = 0; j < 400; j++) bad_ += !fw_in(UDP, IP(155, 133, 200 + j / 200, 1 + j % 200), P(27015 + j % 50, 41000, 0), 20); T(!bad_); }      /* Steam asks hundreds of relays at once */
    T(!fw_talk(bad1, 50000, 40000)); T(!fw_talk(dns, 50000, 40000)); T(!fw_talk(net.ip, 50000, 40000)); T(!fw_talk(0xffffffff, 50000, 40000)); T(!fw_talk(IP(10, 1, 2, 3), 50000, 40000)); T(!fw_talk(IP(224, 0, 0, 1), 50000, 40000)); T(!fw_talk(web, 53, 40000)); T(!fw_talk(web, 1023, 40000));
    /* Discord's voice server: TCP at the other ports for https, only after fw_call() */
    T(!fw_out(TCP, web, P(40000, 2087, 2), 20)); T(!fw_in(TCP, web, P(2087, 40000, 18), 20)); T(fw_call(web, 2087)); T(fw_out(TCP, web, P(40000, 2087, 2), 20)); T(fw_in(TCP, web, P(2087, 40000, 18), 20)); T(!fw_in(TCP, web, P(2087, 40000, 2), 20)); T(!fw_out(TCP, web, P(40000, 2096, 2), 20)); T(!fw_call(web, 22)); T(!fw_call(web, 2088)); T(!fw_call(IP(10, 1, 2, 3), 2087)); T(!fw_call(net.ip ^ 0x01000000, 2087));
    now += 61000; T(!fw_in(UDP, web, P(50000, 40000, 0), 20)); T(!fw_out(UDP, web, P(40000, 50000, 0), 20));
    /* the command */
    T(!cmd("firewall allow tcp 8080")); T(fw_out(TCP, web, P(1, 8080, 2), 20)); T(!fw_out(TCP, web, P(1, 8081, 2), 20)); T(!fw_out(UDP, web, P(1, 8080, 2), 20)); T(!fw_in(TCP, web, P(1, 8080, 2), 20));
    T(!cmd("firewall allow 9000-9010 192.168.1.66")); T(fw_out(TCP, bad1, P(1, 9005, 2), 20)); T(!fw_out(TCP, web, P(1, 9005, 2), 20));
    T(!cmd("firewall block tcp 9004-9006")); T(!fw_out(TCP, bad1, P(1, 9005, 2), 20)); T(fw_out(TCP, bad1, P(1, 9003, 2), 20)); T(fw_out(TCP, bad1, P(1, 9007, 2), 20)); T(!fw_out(TCP, web, P(1, 9007, 2), 20));
    T(!cmd("firewall allow udp 500")); T(fw_out(UDP, web, P(1, 500, 0), 20)); T(!cmd("firewall block icmp")); T(!fw_out(ICMP, web, I(8), 40)); T(!fw_in(ICMP, web, I(8), 40)); T(!fw_ask(ICMP, web, 0, s, 100) && strstr(s, "ping"));
    T(!fw_ask(TCP, web, 22, s, 100) && strstr(s, "port 22 (firewall allow tcp 22)")); T(cmd("firewall block tcp 443 192.168.1.66") && strstr(said, "every address"));
    nrule = 0; fw_load(); T(fw_out(TCP, web, P(1, 8080, 2), 20)); T(fw_out(TCP, bad1, P(1, 9007, 2), 20)); T(!fw_out(TCP, bad1, P(1, 9005, 2), 20)); T(!fw_out(ICMP, web, I(8), 40)); T(fw_out(TCP, web, P(1, 443, 2), 20));
    { const char *no[] = { "firewall allow", "firewall allow tcp", "firewall allow tcp 0", "firewall allow tcp 70000", "firewall allow tcp 9-5", "firewall allow tcp 80x", "firewall allow tcp -5", "firewall allow tcp 80 1.2.3", "firewall allow tcp 80 1.2.3.400", "firewall allow tcp 80 1.2.3.4 5", "firewall allow all", "firewall allow icmp 5", "firewall maybe", "firewall off now", 0 };
      int n = nrule; for (i = 0; no[i]; i++) { all++; if (!cmd(no[i])) { bad++; printf("  FAIL accepted: %s\n", no[i]); } } T(n == nrule); }
    T(!cmd("firewall off")); T(fw_out(TCP, web, P(1, 22, 2), 20)); fw_status(s, 100); T(!strcmp(s, "OFF")); T(!cmd("firewall on")); T(!fw_out(TCP, web, P(1, 22, 2), 20)); T(!cmd("firewall reset")); T(!fw_out(TCP, web, P(1, 8080, 2), 20)); T(fw_out(ICMP, web, I(8), 40));
    for (i = 0; i < 100; i++) { sprintf(s, "firewall allow tcp %d", 10000 + 2 * i); cmd(s); } T(nrule == NR); T(cmd("firewall allow tcp 5")); T(!cmd("firewall"));
    /* a damaged list opens nothing by itself */
    free(cfg); cfg = strdup("tcp 80\ntcp\nudp 1-\n\xff\xfe garbage here and there\ntcp 443 999.1.1.1\n   \n# udp 7\nicmp"); fw_load(); T(nrule == 2 && fw_out(TCP, web, P(1, 80, 2), 20) && !fw_out(TCP, web, P(1, 443, 2), 20) && fw_out(ICMP, web, I(8), 40));
    srand(1); for (i = 0; i < 200000; i++) { int n = rand() % 60, k; u8 *b = malloc(n + 1); for (k = 0; k < n; k++) b[k] = rand(); fw_in(rand() % 20, rand(), b, n); fw_out(rand() % 20, rand(), b, n); free(b); }
    for (i = 0; i < 3000; i++) { int n = rand() % 200, k; free(cfg); cfg = malloc(n + 1); for (k = 0; k < n; k++) cfg[k] = "tcpudi 0123456789-.\n#"[rand() % 21]; cfg[n] = 0; fw_load(); T(nrule <= NR); }
    printf("%s: %d checks, %d bad\n", bad ? "FAILED" : "ALL PASSED", all, bad); return bad != 0;
}
