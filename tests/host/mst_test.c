/* src/kernel/mst.c against a dock made of paper: monitors at two of its ports, a hub at the third with another two; answers in pieces, late, damaged, or none.
 * gcc -w -O1 -fsanitize=address,undefined -Isrc/kernel -o /tmp/mt tests/host/mst_test.c && /tmp/mt */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef unsigned char u8; typedef unsigned short u16; typedef unsigned u32; typedef unsigned long long u64;
#define MST_TEST
static u8 D[0x3000];
#include "paper_dock.h"
static void udelay(u64 u) { if (wait_ > 0) wait_ -= (int)(u / 1000); }
static int dock_get(u32 at, u8 *b, int n) { if (alen && !asent && !wait_) next(); if (at == 0x21) { *b = (u8)can; return 1; } memcpy(b, D + at, n); return n; }
static int dock_put(u32 at, u8 *b, int n) { if (n > 16) bad++; dock_wrote(at, b, n); return n; }
#include "mst.h"
#include "mst.c"
static int run(const char *name, int want) {
    static const int id[4] = { 1, 2, 24, 25 }; static MstPort p[6]; int i, n = mst_find(p, 6), ok = n == want && !bad; for (i = 0; ok && i < n; i++) { u8 e[256]; edid_of(id[i], e); ok = p[i].size == (id[i] & 1 ? 256 : 128) && !memcmp(p[i].ed, e, p[i].size) && p[i].full == 2560 && p[i].free == 2305; } mst_end();
    printf("%s %s: %d monitors %s\n", ok ? "ok  " : "FAIL", name, n, n < 0 ? mst_error() : ""); bad = alen = asent = 0; D[0x2003] = D[0x201] = 0; return !ok; }
int main(void) { int e = 0; e += run("a dock", 4); piece = 17; e += run("answers in small pieces", 4); piece = 40; slow = 30; e += run("slow", 4); slow = 0; one201 = 1; e += run("an older one", 4); one201 = 0; D[0x2003] = 16; e += run("an old answer lies there", 4); mute = 1; e += run("silent", -1); mute = 0; can = 0; e += run("one monitor only", -1); can = 1; hurt = 2; e += run("damaged twice", 4); hurt = 99; e += run("always damaged", -1); printf(e ? "FAILED\n" : "ALL PASSED\n"); return e; }
