/* Net for Wren programs (/home/programs): many small questions to the network at once, without waiting. A program starts a probe and
 * looks later what became of it:
 *   arp   who has this address?                          ping  is it there, how far? (with ttl: who is that many steps away?)
 *   tcp   is this port open? (only the first greeting)   udp   sends these bytes, collects every answer until the time is up
 * The firewall lets a probe through to the own network, for name (53) and time (123) servers anywhere, and where a port is open anyway. */
#include "net.h"
#include "http.h"
#include "../vendor/wren/wren.h"
enum { ARP = 1, PING, TCP_, UDP_ }; enum { WAIT, SENT, OK_, CLOSED, TIMEOUT, UNREACH, EXPIRED, BLOCKED };
typedef struct Ans { struct Ans *next; u32 from; int n; u8 d[1]; } Ans;
typedef struct { int used, id, kind, port, lp, ttl, state, wait, tries, nans; u32 ip, from; u64 t0, made; int us, far; u8 mac[6]; u8 *d; int n; Ans *a; void *owner; } Probe;
#define NP 512
static Probe pr[NP]; static int serial, active; u64 ticks_us(void); u16 net_sum(const void *p, int n, u32 seed); u32 net_pseudo(u32 a, u32 b, int pr, int len); int net_raw(u32 dst, int proto, u8 *f, int len, int ttl); void net_arp(u32 ip); int fw_probe(int proto, u32 ip, int port);
static int P16(const u8 *p) { return p[0] << 8 | p[1]; } static void W16(u8 *p, int v) { p[0] = v >> 8; p[1] = v; } static u32 P32(const u8 *p) { return (u32)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; } static void W32(u8 *p, u32 v) { p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = v; }
static void end(Probe *p, int state, u32 from) { p->state = state; p->from = from; p->us = (int)(ticks_us() - p->t0); active--; }
static void send(Probe *p) {
    u8 f[1600]; int i, ok = 1, i_ = (int)(p - pr); memset(f, 0, 100);
    if (p->kind == ARP) net_arp(p->ip);
    else if (p->kind == PING) { f[34] = 8; W16(f + 38, 0x5345); W16(f + 40, p->lp); for (i = 8; i < 40; i++) f[34 + i] = 'a' + i % 26; W16(f + 36, net_sum(f + 34, 40, 0)); ok = net_raw(p->ip, 1, f, 40, p->ttl); }
    else if (p->kind == TCP_) { W16(f + 34, p->lp); W16(f + 36, p->port); W32(f + 38, 0x51300000u + p->id); f[46] = 6 << 4; f[47] = 2; W16(f + 48, 16384); f[54] = 2; f[55] = 4; W16(f + 56, 1460); W16(f + 50, net_sum(f + 34, 24, net_pseudo(net.ip, p->ip, 6, 24))); ok = net_raw(p->ip, 6, f, 24, p->ttl); }
    else { W16(f + 34, p->lp); W16(f + 36, p->port); W16(f + 38, 8 + p->n); memcpy(f + 42, p->d, p->n); i = net_sum(f + 34, 8 + p->n, net_pseudo(net.ip, p->ip, 17, 8 + p->n)); W16(f + 40, i ? i : 0xffff); ok = net_raw(p->ip, 17, f, 8 + p->n, p->ttl); }
    if (ok) { p->state = SENT; p->t0 = ticks_us(); p->tries++; } (void)i_;                /* 0: the next hop's address is being asked for, again in a moment */
}
int probe_active(void) { return active > 0; }
/* from net_poll(): sends what waits, a few at a time, and ends what took too long */
void probe_tick(void) {
    int i, k = 0; u64 n = ticks_ms(); if (!active) return;
    for (i = 0; i < NP; i++) { Probe *p = &pr[i]; if (!p->used || p->state > SENT) continue;
        if (n - p->made > (u64)p->wait) { if (p->state == WAIT) p->t0 = ticks_us(); end(p, p->nans ? OK_ : TIMEOUT, p->ip); continue; }
        if (net.state != 2) continue; if (p->state == WAIT && k < 12) k++, send(p); else if (p->state == SENT && (p->kind == ARP || p->kind == TCP_) && p->tries < 2 && (ticks_us() - p->t0) / 1000 > (u64)p->wait / 3) send(p); }
}
int probe_arp(u32 ip, const u8 *mac) { int i, k = 0; if (active) for (i = 0; i < NP; i++) if (pr[i].used && pr[i].kind == ARP && pr[i].state == SENT && pr[i].ip == ip) { memcpy(pr[i].mac, mac, 6); end(&pr[i], OK_, ip); k = 1; } return k; }
/* 1: this packet is an answer to a probe. ttl: what was left of it when it came, which tells something about the system that sent it */
int probe_in(int proto, u32 src, const u8 *p, int len, int ttl) {
    int i; if (!active) return 0;
    if (proto == 1 && len >= 8) {
        if (p[0] == 0 && P16(p + 4) == 0x5345) { for (i = 0; i < NP; i++) if (pr[i].used && pr[i].kind == PING && pr[i].state == SENT && pr[i].lp == P16(p + 6) && pr[i].ip == src) pr[i].far = ttl, end(&pr[i], OK_, src); return 1; }
        if ((p[0] == 11 || p[0] == 3) && len >= 36) { const u8 *o = p + 8; int h = (o[0] & 15) * 4, pn = o[9]; u32 dst; const u8 *q = o + h; if (h < 20 || 8 + h + 8 > len) return 0; memcpy(&dst, o + 16, 4);
            for (i = 0; i < NP; i++) { Probe *b = &pr[i]; if (!b->used || b->state != SENT || b->ip != dst) continue; if ((b->kind == PING && pn == 1 && P16(q + 4) == 0x5345 && P16(q + 6) == b->lp) || (b->kind == TCP_ && pn == 6 && P16(q) == b->lp) || (b->kind == UDP_ && pn == 17 && P16(q) == b->lp)) { end(b, p[0] == 11 ? EXPIRED : UNREACH, src); return 1; } } }
        return 0;
    }
    if (proto == 6 && len >= 20) for (i = 0; i < NP; i++) { Probe *b = &pr[i]; if (!b->used || b->kind != TCP_ || b->ip != src || b->port != P16(p) || b->lp != P16(p + 2)) continue;
        if ((p[13] & 18) == 18) { u8 f[100]; memset(f, 0, 100); W16(f + 34, b->lp); W16(f + 36, b->port); memcpy(f + 38, p + 8, 4); f[46] = 5 << 4; f[47] = 4; W16(f + 50, net_sum(f + 34, 20, net_pseudo(net.ip, src, 6, 20))); net_raw(src, 6, f, 20, 64); if (b->state == SENT) end(b, OK_, src); }      /* open; and never mind */
        else if (p[13] & 4 && b->state == SENT) end(b, CLOSED, src); return 1; }
    if (proto == 17 && len >= 8) for (i = 0; i < NP; i++) { Probe *b = &pr[i]; Ans *a, **q; int n = P16(p + 4) - 8; if (!b->used || b->kind != UDP_ || b->lp != P16(p + 2) || b->state != SENT) continue; if (n < 0 || n > len - 8) return 1; if ((b->ip & 0xF0) != 0xE0 && b->ip != src) return 1;
        if (b->nans < 80) { a = malloc(sizeof *a + n); a->next = 0; a->from = src; a->n = n; memcpy(a->d, p + 8, n); for (q = &b->a; *q; q = &(*q)->next); *q = a; b->nans++; } if ((b->ip & 0xF0) != 0xE0) end(b, OK_, src); return 1; }
    return 0;
}
static void drop(Probe *p) { Ans *a; if (p->used && p->state <= SENT) active--; while ((a = p->a)) p->a = a->next, free(a); free(p->d); memset(p, 0, sizeof *p); }

/* ---- for Wren ---- */
#define NUM(i) ((int)wrenGetSlotDouble(vm, i))
#define STR(i) (wrenGetSlotType(vm, i) == WREN_TYPE_STRING ? wrenGetSlotString(vm, i) : "")
static void ipstr(u32 ip, char *o) { sprintf(o, "%d.%d.%d.%d", IP4(ip)); }
static int ipnum(const char *s, u32 *ip) { u32 v = 0; int i; for (i = 0; i < 4; i++) { char *e; unsigned long x; if (!isdigit((u8)*s)) return 0; x = strtoul(s, &e, 10); if (x > 255 || *e != (i < 3 ? '.' : 0)) return 0; v |= (u32)x << i * 8; s = e + 1; } *ip = v; return 1; }
static void str_(WrenVM *vm, const char *s) { wrenSetSlotString(vm, 1, s); wrenInsertInList(vm, 0, -1, 1); } static void num_(WrenVM *vm, double d) { wrenSetSlotDouble(vm, 1, d); wrenInsertInList(vm, 0, -1, 1); }
static void n_info(WrenVM *vm) {
    char b[40]; wrenEnsureSlots(vm, 3); wrenSetSlotNewList(vm, 0); num_(vm, net.state); ipstr(net.ip, b); str_(vm, b); ipstr(net.mask, b); str_(vm, b); ipstr(net.gw, b); str_(vm, b); ipstr(net.dns, b); str_(vm, b);
    sprintf(b, "%02X:%02X:%02X:%02X:%02X:%02X", net.mac[0], net.mac[1], net.mac[2], net.mac[3], net.mac[4], net.mac[5]); str_(vm, b); str_(vm, net.nic ? net.nic->name : ""); str_(vm, net.nic ? net.nic->kind : ""); num_(vm, (double)net.rx); num_(vm, (double)net.tx);
}
/* start_(kind, address, port, ttl, milliseconds, bytes): a number for poll_, or null when it cannot be */
static void n_start(WrenVM *vm) {
    int i, kind = NUM(1), port = NUM(3), ttl = NUM(4), n = 0; u32 ip; Probe *p; const char *d = wrenGetSlotType(vm, 6) == WREN_TYPE_STRING ? wrenGetSlotBytes(vm, 6, &n) : "";
    if (!ipnum(STR(2), &ip) || kind < ARP || kind > UDP_ || n > 1400) { wrenSetSlotNull(vm, 0); return; } for (i = 0; i < NP && pr[i].used; i++); if (i == NP) { wrenSetSlotNull(vm, 0); return; }
    p = &pr[i]; memset(p, 0, sizeof *p); p->used = 1; p->id = ++serial; p->owner = wrenGetUserData(vm); p->kind = kind; p->ip = ip; p->port = port; p->ttl = ttl > 0 && ttl < 256 ? ttl : 64; p->wait = NUM(5) > 0 ? NUM(5) : 1000; p->made = ticks_ms(); p->lp = 61000 + (serial * 7) % 4000 ; if (kind == PING) p->lp = serial & 0xffff;
    if (n) p->d = malloc(n), memcpy(p->d, d, n), p->n = n; active++;
    if (kind == ARP ? ((ip ^ net.ip) & net.mask) != 0 : !fw_probe(kind == PING ? 1 : kind == TCP_ ? 6 : 17, ip, port)) { p->t0 = ticks_us(); end(p, BLOCKED, ip); }
    wrenSetSlotDouble(vm, 0, p->id);
}
/* poll_(number): null while it is on its way, then [what, milliseconds, from, more]; more: the hardware address, the ttl of a ping's answer, or a list of [from, bytes] */
static void n_poll(WrenVM *vm) {
    static const char *const w[] = { "", "", "ok", "closed", "timeout", "unreachable", "expired", "blocked" }; int i, id = NUM(1); Probe *p = 0; char b[40]; Ans *a; for (i = 0; i < NP; i++) if (pr[i].used && pr[i].id == id) p = &pr[i];
    wrenEnsureSlots(vm, 5); if (p && p->state <= SENT) { wrenSetSlotNull(vm, 0); return; } wrenSetSlotNewList(vm, 0); if (!p) { str_(vm, "timeout"); num_(vm, 0); str_(vm, ""); wrenSetSlotNull(vm, 1); wrenInsertInList(vm, 0, -1, 1); return; }
    str_(vm, w[p->state]); num_(vm, p->us / 1000.0); ipstr(p->from, b); str_(vm, b);
    if (p->kind == ARP && p->state == OK_) { sprintf(b, "%02X:%02X:%02X:%02X:%02X:%02X", p->mac[0], p->mac[1], p->mac[2], p->mac[3], p->mac[4], p->mac[5]); str_(vm, b); }
    else if (p->kind == PING && p->state == OK_) num_(vm, p->far);
    else { wrenSetSlotNewList(vm, 1); for (a = p->a; a; a = a->next) { wrenSetSlotNewList(vm, 2); ipstr(a->from, b); wrenSetSlotString(vm, 3, b); wrenInsertInList(vm, 2, -1, 3); wrenSetSlotBytes(vm, 3, (char *)a->d, a->n); wrenInsertInList(vm, 2, -1, 3); wrenInsertInList(vm, 1, -1, 2); } wrenInsertInList(vm, 0, -1, 1); }
    drop(p);
}
static void n_cancel(WrenVM *vm) { int i, id = NUM(1); for (i = 0; i < NP; i++) if (pr[i].used && pr[i].id == id) drop(&pr[i]); }
/* pages, also several at once: get_(address, body or null, extra head lines), then got_(number) */
static struct { int id, thrown; HReq *q; void *owner; u64 t0; } web[24];
static void n_get(WrenVM *vm) {
    int i; for (i = 0; i < 24 && web[i].id; i++); if (i == 24) { wrenSetSlotNull(vm, 0); return; }
    web[i].q = http_start(STR(1), wrenGetSlotType(vm, 2) == WREN_TYPE_STRING ? STR(2) : 0, wrenGetSlotType(vm, 3) == WREN_TYPE_STRING ? STR(3) : 0, 0, H_NOCOOKIE | H_RELOAD | H_QUIET | H_HOME); web[i].thrown = wrenGetSlotType(vm, 3) == WREN_TYPE_STRING && !*STR(3); web[i].id = ++serial; web[i].owner = wrenGetUserData(vm); web[i].t0 = ticks_ms(); wrenSetSlotDouble(vm, 0, web[i].id);
}
static void n_got(WrenVM *vm) {                                                /* null: on its way; [status, type, error, contents, address, ms] */
    int i, id = NUM(1); HReq *q; for (i = 0; i < 24 && web[i].id != id; i++); wrenEnsureSlots(vm, 3); if (i < 24 && web[i].q->state != 2) { wrenSetSlotNull(vm, 0); return; } wrenSetSlotNewList(vm, 0); if (i == 24) { num_(vm, 0); str_(vm, ""); str_(vm, "stopped"); str_(vm, ""); str_(vm, ""); num_(vm, 0); return; }
    q = web[i].q; num_(vm, q->r.status); str_(vm, q->r.type); str_(vm, q->ok ? "" : q->r.error); wrenSetSlotBytes(vm, 1, q->r.data ? q->r.data : "", q->r.data && !web[i].thrown ? q->r.len : 0); wrenInsertInList(vm, 0, -1, 1); str_(vm, q->r.url); num_(vm, (double)(ticks_ms() - web[i].t0)); http_drop(q); web[i].id = 0;
}
static void n_far(WrenVM *vm) { int i, id = NUM(1); for (i = 0; i < 24 && web[i].id != id; i++); wrenSetSlotDouble(vm, 0, i < 24 ? web[i].q->got : 0); }
static void n_drop(WrenVM *vm) { int i, id = NUM(1); for (i = 0; i < 24; i++) if (web[i].id == id && id) http_drop(web[i].q), web[i].id = 0; }
int wifi_seen(int i, char *ssid, u8 *bssid, int *chan, int *rssi, const char **sec, int *ours, int *age); int wifi_look(void);
static void n_wifi(WrenVM *vm) {
    int i, ch, rs, ours, age; char s[40], b[30]; u8 m[6]; const char *sec; wrenEnsureSlots(vm, 4); wrenSetSlotNewList(vm, 0);
    for (i = 0; wifi_seen(i, s, m, &ch, &rs, &sec, &ours, &age); i++) { sprintf(b, "%02X:%02X:%02X:%02X:%02X:%02X", m[0], m[1], m[2], m[3], m[4], m[5]); wrenSetSlotNewList(vm, 1); wrenSetSlotString(vm, 2, s); wrenInsertInList(vm, 1, -1, 2); wrenSetSlotString(vm, 2, b); wrenInsertInList(vm, 1, -1, 2); wrenSetSlotDouble(vm, 2, ch); wrenInsertInList(vm, 1, -1, 2); wrenSetSlotDouble(vm, 2, rs); wrenInsertInList(vm, 1, -1, 2); wrenSetSlotString(vm, 2, sec); wrenInsertInList(vm, 1, -1, 2); wrenSetSlotBool(vm, 2, ours != 0); wrenInsertInList(vm, 1, -1, 2); wrenSetSlotDouble(vm, 2, age); wrenInsertInList(vm, 1, -1, 2); wrenInsertInList(vm, 0, -1, 1); }
}
int wifi_names(char names[][64], int max) { int i, j, n = 0, ch, rs, ours, age; char s[40]; u8 m[6]; const char *sec; for (i = 0; n < max && wifi_seen(i, s, m, &ch, &rs, &sec, &ours, &age); i++) { for (j = 0; j < n && strcmp(names[j], s); j++); if (*s && j == n) strcpy(names[n++], s); } return n; }      /* for Tab in the terminal */
static void n_look(WrenVM *vm) { wrenSetSlotBool(vm, 0, wifi_look() != 0); }
static void n_bytes(WrenVM *vm) { random_bytes(&serial, 0); { u8 r[4]; random_bytes(r, 2); wrenSetSlotDouble(vm, 0, r[0] << 8 | r[1]); } }
static void n_sig(WrenVM *vm) { u8 m[6]; const char *p = STR(1); int i; char d[102]; for (i = 0; i < 6; i++) m[i] = (u8)strtoul(p + i * 3, 0, 16); memset(d, 255, 6); for (i = 0; i < 16; i++) memcpy(d + 6 + i * 6, m, 6); wrenSetSlotBytes(vm, 0, d, 102); }
void net_wake(const u8 *d, int n); static void n_wake(WrenVM *vm) { int n; const char *d; if (wrenGetSlotType(vm, 1) != WREN_TYPE_STRING) return; d = wrenGetSlotBytes(vm, 1, &n); if (n == 102) net_wake((const u8 *)d, n); }
void net_api(WrenVM *vm, const char *sig, WrenForeignMethodFn *out) {
    static const struct { const char *sig; WrenForeignMethodFn fn; } t[] = { { "info_", n_info }, { "start_(_,_,_,_,_,_)", n_start }, { "poll_(_)", n_poll }, { "cancel(_)", n_cancel }, { "get_(_,_,_)", n_get }, { "got_(_)", n_got }, { "far_(_)", n_far }, { "drop_(_)", n_drop }, { "wifi_", n_wifi }, { "wifiLook()", n_look }, { "random", n_bytes }, { "magic_(_)", n_sig }, { "wake_(_)", n_wake }, { 0, 0 } };
    int i; for (i = 0; t[i].sig; i++) if (!strcmp(t[i].sig, sig)) *out = t[i].fn;
}
void net_forget(void *owner) { int i; for (i = 0; i < NP; i++) if (pr[i].used && pr[i].owner == owner) drop(&pr[i]); for (i = 0; i < 24; i++) if (web[i].id && web[i].owner == owner) http_drop(web[i].q), web[i].id = 0; }
