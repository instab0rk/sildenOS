#!/bin/bash
# Datagrams of a call go out while a picture is drawn, whole and in order, and never in the middle of the network's own work (lxnet_burst, udp_out in src/kernel/lxsock.c): tests/host/burst_test.sh
cd "$(dirname "$0")/../.."; B=$(mktemp -d); trap 'rm -rf "$B"' EXIT
{ cat <<'C'
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef unsigned char u8; typedef unsigned short u16; typedef unsigned u32; typedef unsigned long long u64; typedef struct Tcp Tcp; static u64 ns = 1000000000, moved_at; static int tid, inside, sent, bad, total, wrong; static u32 next_;
static u64 now_ns(void) { return ns; } static u64 ticks_ms(void) { return ns / 1000000; } static int thread_id(void) { return tid; } int net_inside(void) { return inside; } void lxnet_burst(void); static int fw_talk(u32 ip, int p, int l) { return 1; } static int udp_ask(int l, const void *d, int n) { return 1; }
static int udp_to(u32 ip, int sp, int dp, const void *d, int n) { const u8 *q = d; int i; u32 no; memcpy(&no, q, 4); if (no != next_++ || n != 4 + no % 1400 || ip != 7 || dp != 5000) wrong++; for (i = 4; i < n; i++) if (q[i] != (u8)(no + i)) wrong++; sent++; lxnet_burst(); return 1; }
C
grep -h '^enum { NRX' src/kernel/lxsock.c; grep -h '^typedef struct Net_' src/kernel/lxsock.c; grep -h '^typedef struct { u16 n, port' src/kernel/lxsock.c; grep -hE '^static (void|u32|int) ring_(in|out)\(' src/kernel/lxsock.c; echo 'static Net_ *nets[NNET];'; grep -hE '^static int in_pump|^static void udp_out|^void lxnet_burst' src/kernel/lxsock.c
cat <<'C'
static void is(const char *w, int ok) { total++; bad += !ok; printf("  %s  %s\n", ok ? "ok  " : "FAIL", w); } static u32 made; static Net_ *n; static void put1(void) { u8 b[1500]; Dgram h; int i; h.n = 4 + made % 1400; h.port = 5000; h.ip = 7; if (n->tw == n->tr) n->first = ns; ring_in(n->tx, NTX, &n->tw, n->tr, (u8 *)&h, 8); memcpy(b, &made, 4); for (i = 4; i < h.n; i++) b[i] = (u8)(made + i); ring_in(n->tx, NTX, &n->tw, n->tr, b, h.n); made++; }
int main(void) { int i, k; nets[3] = n = calloc(1, sizeof *n); n->udp = 1; n->want = W_OPEN; n->lport = 9; n->tx = malloc(NTX); put1(); put1(); lxnet_burst(); is("both go out", sent == 2 && !wrong); put1(); lxnet_burst(); is("not at every row", sent == 2); ns += 400000; lxnet_burst(); is("but soon", sent == 3);
    put1(); ns += 400000; inside = 1; lxnet_burst(); is("not in the middle of the network's work", sent == 3); inside = 0; tid = 1; lxnet_burst(); is("only on the main core", sent == 3); tid = 0; lxnet_burst(); is("then it goes", sent == 4); for (i = 0; i < 200000; i++) { for (k = rand() % 20; k; k--) put1(); ns += rand() % 600000; lxnet_burst(); } ns += 1000000; lxnet_burst(); is("two million, whole and in order", sent == (int)made && !wrong && made > 1500000); is("how long they waited is known", late_n > 0 && late_most >= 400 && late_most < 2000); puts(bad ? "FAILED" : "ALL PASSED"); return bad; }
C
} > $B/t.c; gcc -w -O1 $B/t.c -o $B/t 2>&1 | head -8; timeout 40 $B/t
