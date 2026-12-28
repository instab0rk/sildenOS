/* src/kernel/board.c against an IT8689E made of paper: found, read, full speed and back; what is not an IT8689E is left alone.
 * gcc -w -O1 -fsanitize=address,undefined -o /tmp/bo tests/host/board_test.c && /tmp/bo */
#include <stdio.h>
#include <string.h>
#include <assert.h>
typedef unsigned char u8; typedef unsigned short u16; typedef unsigned u32; typedef unsigned long long u64;
static u8 sio[256], ec[256], ld4[256]; static int open_, idx, eidx, step, writes, id = 0x8689; static const u8 key[] = { 0x87, 1, 0x55, 0x55 };
static void outb_(int p, int v) {
    if (p == 0x2E) { if (!open_) { step = v == key[step] ? step + 1 : 0; if (step == 4) open_ = 1, step = 0; return; } idx = v; return; }
    if (p == 0x2F) { assert(open_); if (idx == 2 && v == 2) { open_ = 0; return; } if (idx == 7) sio[7] = v; else { assert(sio[7] == 4 && idx == 0xF3); ld4[idx] = v; } return; }
    if (p == 0xA45) { eidx = v; return; } if (p == 0xA46) { assert(!(ld4[0xF3] & 6)); ec[eidx] = v; writes++; return; } assert(!"another port");
}
static int inb_(int p) { if (p == 0x2F) { if (!open_) return 255; return idx == 0x20 ? id >> 8 : idx == 0x21 ? id & 255 : sio[7] == 4 ? ld4[idx] : 0; } if (p == 0xA46) { assert(!(ld4[0xF3] & 6)); return ec[eidx]; } assert(!"another port"); return 255; }
#define BOARD_TEST
#include "../../src/kernel/board.c"
int main(void) {
    u8 was[256]; int i; ld4[0x30] = 1; ld4[0x60] = 0x0A; ld4[0x61] = 0x40; ld4[0xF3] = 0x0F; ec[0x58] = 0x90; ec[0x29] = 38; ec[0x2A] = 0x80; ec[0x2B] = 61; ec[0x0D] = 0xBC; ec[0x18] = 2; ec[0x0E] = ec[0x19] = 255; for (i = 0; i < 6; i++) ec[r_ctl[i]] = 0x80 | i, ec[r_duty[i]] = 90 + i;
    id = 0x5555; assert(find_chip(0) == 0x5555 && !chip && !open_); puts("ok   another chip is left alone"); id = 0x8689; assert(find_chip(0) == 0x8689 && chip == 0x8689 && base == 0xA45 && !open_ && ld4[0xF3] == 0x0F); puts("ok   found");
    read_chip(0); assert(b_t[0] == 38 && b_t[1] == -1 && b_t[2] == 61 && b_r[0] == 964 && b_r[1] == 0 && b_n == 964 && !writes && ld4[0xF3] == 0x0F); puts("ok   temperatures and fans, nothing written"); memcpy(was, ec, 256);
    assert(full_chip((void *)1) == 6); for (i = 0; i < 6; i++) assert(ec[r_duty[i]] == 255 && ec[r_ctl[i]] == i); i = writes; full_chip((void *)1); assert(writes == i); full_chip(0); assert(!memcmp(was, ec, 256) && ld4[0xF3] == 0x0F && !open_); puts("ok   full speed, and exactly as before afterwards\nALL PASSED"); return 0;
}
