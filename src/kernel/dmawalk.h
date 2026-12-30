/* Where memory really is that a device names. Some firmware switches AMD's IOMMU on (DMA protection before the start), as on the Yoga 6: then its drivers give devices other addresses than ours, and whoever wants to
 * follow what the firmware told a device has to look them up in the IOMMU's own tables. This only reads. AMD I/O Virtualization Technology (IOMMU) Specification, 48882: 2.2.2 the devices, 2.2.3 the pages, 5.2 the table IVRS.
 * Test: tests/host/dmawalk_test.c */
int mapped(u64 a);
/* the registers of the one that this device goes through, or 0 */
static u64 iommu_of(const u8 *t, int bdf) {
    const u8 *p, *e; int hit = 0; if (!t) return 0; e = t + *(const u32 *)(t + 4);
    for (p = t + 48; p + 24 <= e && *(const u16 *)(p + 2) >= 8; p += *(const u16 *)(p + 2)) {
        const u8 *q, *pe = p + *(const u16 *)(p + 2); int from = -1; if (pe > e) break; if ((p[0] != 0x10 && p[0] != 0x11 && p[0] != 0x40) || *(const u16 *)(p + 16)) continue;
        for (q = p + (p[0] == 0x10 ? 24 : 40); q + 4 <= pe;) { int ty = q[0], id = *(const u16 *)(q + 1), n = ty < 0x40 ? 4 : ty < 0x80 ? 8 : ty == 0xF0 && q + 22 <= pe ? 22 + q[21] : 0; if (!n) break;
            if (ty == 1 || ((ty == 2 || ty == 0x42 || ty == 0x46) && id == bdf)) hit = 1; else if (ty == 3 || ty == 0x43 || ty == 0x47) from = id; else if (ty == 4 && from >= 0) { if (bdf >= from && bdf <= id) hit = 1; from = -1; } q += n; }
        if (hit) return *(const u64 *)(p + 8); }
    return 0;
}
/* dt: the register that says where the table of devices is and how long. 0: this device cannot reach the address */
static u64 dma_walk(u64 dt, int bdf, u64 a) {
    u64 p = (dt & 0xFFFFFFFFFF000ULL) + (u64)bdf * 32, d, e, m; int l, next, s; if ((u64)bdf * 32 >= ((dt & 511) + 1) * 4096 || !mapped(p)) return 0;
    d = *(volatile u64 *)p; if (!(d & 1)) return a; if (!(d & 2) || d >> 55 & 1) return 0; l = d >> 9 & 7; if (!l) return a; if (l == 7 || (l < 6 && a >> (12 + 9 * l))) return 0; p = d & 0xFFFFFFFFFF000ULL;
    for (;;) {
        s = 12 + 9 * (l - 1); if (!mapped(p)) return 0; e = ((volatile u64 *)p)[a >> s & 511]; if (!(e & 1)) return 0; next = e >> 9 & 7; p = e & 0xFFFFFFFFFF000ULL;
        if (next == 7) { for (s = 12; s < 51 && p >> s & 1; s++); s++; next = 0; }      /* a size of its own: as many ones as the address ends with */
        if (!next) { m = (1ULL << s) - 1; return (p & ~m) | (a & m); } if (next >= l) return 0; if (l - next > 1 && (a >> (12 + 9 * next) & ((1ULL << 9 * (l - 1 - next)) - 1))) return 0; l = next;
    }
}
