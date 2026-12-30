/* src/kernel/dmawalk.h, with tables made here.   gcc -w -fsanitize=address,undefined -fno-sanitize=alignment -o /tmp/t tests/host/dmawalk_test.c && /tmp/t */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef uint64_t u64;
#include "../../src/kernel/dmawalk.h"
static u8 *room; static int used; enum { PAGES = 64 };
int mapped(u64 a) { return a >= (u64)room && a < (u64)room + PAGES * 4096; }
static u64 *page(void) { return (u64 *)(room + 4096 * used++); }
int main(void) {
    u64 *dt, *l3, *l2, *l1, *l4, r; int b = 4 << 8 | 4, o = 9 << 8; u8 t[200] = { 0 }; room = aligned_alloc(4096, PAGES * 4096); memset(room, 0, PAGES * 4096);
    dt = (u64 *)room; used = 32; r = (u64)dt | 31; l3 = page(); l2 = page(); l1 = page(); l4 = page();
    assert(dma_walk(r, b, 0x1234) == 0x1234);                          /* no entry: as it is */
    dt[b * 4] = (u64)l3 | 3 << 9 | 3; l3[1] = (u64)l2 | 2 << 9 | 1; l2[2] = (u64)l1 | 1 << 9 | 1; l1[5] = 0xAE07F000 | 1;      /* three levels */
    assert(dma_walk(r, b, 0x40405678) == 0xAE07F678); assert(!dma_walk(r, b, 0x40406000)); assert(!dma_walk(r, b, 0x80405000)); assert(!dma_walk(r, b, 1ULL << 40));
    l2[3] = 0xB0000000 | 1; assert(dma_walk(r, b, 0x40723456) == 0xB0123456);                       /* 2 MB */
    l1[8] = l1[9] = 0xC0000000 | 7 << 9 | 1; assert(dma_walk(r, b, 0x40409abc) == 0xC0001abc);      /* 8 KB, twice the same */
    l1[16] = 0xC0007000 | 7 << 9 | 1; assert(dma_walk(r, b, 0x40410abc) == 0xC0000abc);             /* 64 KB */
    dt[o * 4] = 1; assert(!dma_walk(r, o, 0x1000)); dt[o * 4] = 3; assert(dma_walk(r, o, 0x1000) == 0x1000); dt[o * 4] = (u64)l4 | 4 << 9 | 3; l4[0] = (u64)l1 | 1 << 9 | 1;      /* four levels, two left out */
    assert(dma_walk(r, o, 0x5010) == 0xAE07F010); assert(!dma_walk(r, o, 0x205010)); l4[1] = (u64)room + (1 << 30) | 1 << 9 | 1; assert(!dma_walk(r, o, 1ULL << 39)); assert(!dma_walk((u64)dt | 0, b, 0x1000)); dt[o * 4] |= 1ULL << 55; assert(!dma_walk(r, o, 0x5010));
    memcpy(t, "IVRS", 4); *(u32 *)(t + 4) = 48 + 32 + 40; t[48] = 0x21; *(u16 *)(t + 50) = 32; { u8 *p = t + 80; p[0] = 0x10; *(u16 *)(p + 2) = 40; *(u64 *)(p + 8) = 0xFD200000; p[24] = 3; *(u16 *)(p + 25) = 8; p[28] = 4; *(u16 *)(p + 29) = 0x404; p[32] = 2; *(u16 *)(p + 33) = 0x900; }
    assert(iommu_of(t, b) == 0xFD200000); assert(iommu_of(t, 0x900) == 0xFD200000); assert(!iommu_of(t, 0x405)); assert(!iommu_of(0, b)); puts("ALL PASSED"); return 0;
}
