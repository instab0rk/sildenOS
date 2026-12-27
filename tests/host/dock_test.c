/* src/kernel/dock.c against an AUX engine and a dock made here: what it says, "later" and lost answers, short answers, a dock left in the mode for several monitors, nothing there.
 * gcc -w -O1 -fsanitize=address,undefined -Isrc/kernel -o /tmp/dk tests/host/dock_test.c && /tmp/dk */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define DOCK_TEST
typedef unsigned char u8; typedef unsigned u32; typedef unsigned long long u64;
#define T_HI ""
#define T_BAD ""
#define T_OK ""
#define T_TEXT ""
#define T_SUB ""
static char out[8192]; static int say(const char *f, ...) { va_list a; va_start(a, f); vsnprintf(out + strlen(out), sizeof out - strlen(out), f, a); va_end(a); return 0; }
#define printf say
static void udelay(u64 u) {}
static u32 R[0x3000]; static u8 dpcd[0x100000], ed[128], fifo[32], rep[32]; static int at, rat, nrep, later, lost, brief, dead, wake, off, dis, bad, mst; enum { B = 0x1F50 + 3 * 0x1C };
static void answer(void) {
    int n = R[B + 1] >> 16 & 31, cmd = fifo[0] >> 4, len = n > 3 ? fifo[3] + 1 : 0, i; u32 a = (fifo[0] & 15) << 16 | fifo[1] << 8 | fifo[2]; nrep = 0; R[B + 4] = 0;
    if (n != at || n < 3) bad++; if (!(R[0x28DC] & 0x10000) || !(R[B + 2] & 0x10000)) bad++;
    if (dead || (lost && rand() % 4 == 0)) { R[B + 4] = 1 | 0x80; return; }
    if (later && rand() % 2) { rep[0] = cmd & 8 ? 0x20 : 0x80; nrep = 1; }
    else if (cmd == 9) { rep[0] = 0; if (brief && len > 5) len = 5; for (i = 0; i < len; i++) rep[1 + i] = dpcd[a + i]; nrep = 1 + len; }
    else if (cmd == 8) { if (n != 4 + len) bad++; for (i = 0; i < len; i++) dpcd[a + i] = fifo[4 + i]; rep[0] = 0; nrep = 1; }
    else if (a != 0x50 || (dpcd[0x111] & 1) || mst) { rep[0] = 0x40; nrep = 1; }
    else if (cmd & 1) { rep[0] = 0; if (brief && len > 7) len = 7; for (i = 0; i < len; i++) rep[1 + i] = ed[off++ & 127]; nrep = 1 + len; }
    else { off = fifo[4]; rep[0] = 0; nrep = 1; }
    R[B + 4] = 1 | nrep << 24;
}
static u32 rd(u32 r) { if (r == B + 6) return (u32)(rat < nrep ? rep[rat++] : (bad++, 0)) << 8; if (r == B + 2) return R[r] & 0x10000 ? R[r] | 4 : R[r]; return R[r]; }
static void wr(u32 r, u32 v) {
    if (r == B + 6) { if (v >> 31) at = 0, rat = v >> 16 & 31; if (v & 1) { rat = 0; return; } if (v >> 31 || at) { if (at < 32) fifo[at++] = v >> 8; } return; }
    if (r == B + 3 && v & 2) R[B + 4] &= ~1u; if (r == B) R[r] = v & 16 ? v | 32 : v & ~32u; else R[r] = v; if (r == B + 1 && v & 1) { R[r] &= ~1u; answer(); }
}
#include "dock.c"
#undef printf
static int run(const char *name, const char *want) { int ok; out[0] = 0; bad = 0; dock_say_(3); ok = strstr(out, want) && !bad && !(R[B + 2] & 0x10000); printf("%s%s (%d)\n%s", ok ? "ok   " : "FAIL ", name, bad, out); return !ok; }
int main(void) {
    static const u8 cap[16] = { 0x14, 0x1E, 0xC4, 0x81, 1, 0x15, 1, 0x81, 0, 0, 4, 0, 15, 0, 4, 0 }, tim[18] = { 0x56, 0x5E, 0, 0xA0, 0xA0, 0xA0, 0x29, 0x50, 0x30, 0x20, 0x35, 0 }; static const u8 nm[18] = { 0, 0, 0, 0xFC, 0, 'H', 'P', ' ', 'E', '2', '7', 10, 32, 32 }; int i, s = 0, e = 0;
    memcpy(dpcd, cap, 16); dpcd[0x21] = 1; dpcd[0x200] = 0x41; dpcd[0x500] = 0x90; dpcd[0x501] = 0xCC; dpcd[0x502] = 0x24; memcpy(dpcd + 0x503, "SYNA5", 5); ed[1] = ed[2] = ed[3] = ed[4] = ed[5] = ed[6] = 255; memcpy(ed + 54, tim, 18); memcpy(ed + 72, nm, 18); for (i = 0; i < 127; i++) s += ed[i]; ed[127] = -s;
    R[B] = 0x01340101; R[0x28DC] = 0x10000;
    e += run("a dock", "HP E27: 2560 x 1440, 59.9"); if (dpcd[0x600] != 1) e++, printf("FAIL not woken\n");
    brief = 1; e += run("short answers", "HP E27: 2560"); brief = 0; later = 1; e += run("later", "HP E27: 2560"); later = 0; for (i = 0; i < 1; i++) { lost = 1; srand(3); e += run("lost answers", "DisplayPort 1.4"); lost = 0; }
    dpcd[0x111] = 7; e += run("left in the mode for several", "HP E27: 2560"); mst = 1; e += run("no monitor", "it says no"); mst = 0; R[B] = 0; R[0x28DC] = 0; e += run("engine and pad were off", "HP E27"); if (R[0x28DC]) e++, printf("FAIL pad not put back\n");
    R[B] = 0x01340101; dead = 1; e += run("nobody there", "no answer"); printf(e ? "FAILED\n" : "ALL PASSED\n"); return e; }
