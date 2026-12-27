/* The firmware of an AMD graphics chip carries small programs ("command tables") for the things that depend on how the board is built, such as starting a transmitter. They are written
 * for a made-up processor. This runs them. The rules: Linux, amdgpu/atom.c (AMD, MIT licence). tests/host/atom_test.c runs one here; every number that a program can choose is checked */
#ifndef ATOM_TEST
#include "kernel.h"
#endif
enum { REG, PS, WS, FB, ID, IMM, PLL, MC, SCRATCH = 8192 };
static u8 *rom; static u32 rom_n; static volatile u32 *mmio; static u32 mmio_n;      /* the firmware; the registers and how many */
static u32 ctabs, dtabs, block, fb_at, quot, rest, attr_, rblock, shift_, scratch[SCRATCH]; static int equal, above, iomode, deep, bad, steps; static u16 iio[256]; static u64 t0_;
int atom_errors(void) { return bad; }
static u32 u8at(u32 a) { if (a >= rom_n) { bad |= 1; return 0; } return rom[a]; }
static u32 u16at(u32 a) { return u8at(a) | u8at(a + 1) << 8; }
static u32 u32at(u32 a) { return u16at(a) | u16at(a + 2) << 16; }
static u32 rreg(u32 r) { if (r >= mmio_n) { bad |= 2; return 0; } return mmio[r]; }
static void wreg(u32 r, u32 v) { if (r >= mmio_n) { bad |= 2; return; } mmio[r] = v; }
static u32 ones(u32 n) { return n ? 0xFFFFFFFFu >> ((32 - n) & 31) : 0; }
/* registers that are reached through others, by an even smaller program */
static u32 indirect(u32 p, u32 index, u32 data) {
    u32 t = 0xCDCDCDCD, m, s; int i;
    for (i = 0; i < 1000; i++) switch (u8at(p)) {
        case 0: p++; break; case 2: t = rreg(u16at(p + 1)); p += 3; break; case 3: wreg(u16at(p + 1), t); p += 3; break;
        case 4: t &= ~(ones(u8at(p + 1)) << (u8at(p + 2) & 31)); p += 3; break; case 5: t |= ones(u8at(p + 1)) << (u8at(p + 2) & 31); p += 3; break;
        case 6: case 7: case 8: m = ones(u8at(p + 1)); s = u8at(p) == 6 ? index : u8at(p) == 7 ? attr_ : data; t = (t & ~(m << (u8at(p + 3) & 31))) | (s >> (u8at(p + 2) & 31) & m) << (u8at(p + 3) & 31); p += 4; break;
        case 9: return t; default: bad |= 4; return 0; }
    bad |= 4; return 0;
}
static const u32 masks[8] = { 0xFFFFFFFF, 0xFFFF, 0xFFFF00, 0xFFFF0000, 0xFF, 0xFF00, 0xFF0000, 0xFF000000 }; static const u8 shifts[8] = { 0, 0, 8, 16, 0, 8, 16, 24 }, first_[8] = { 0, 0, 1, 2, 0, 1, 2, 3 };
static const u8 parts[8][4] = {{ 0, 0, 0, 0 }, { 1, 2, 3, 0 }, { 1, 2, 3, 0 }, { 1, 2, 3, 0 }, { 4, 5, 6, 7 }, { 4, 5, 6, 7 }, { 4, 5, 6, 7 }, { 4, 5, 6, 7 }};
typedef struct { u32 *ps, ws[256]; int nps, nws; u32 start, at; } Run;
static u32 plain(Run *r, int part) { u32 v; if (!part) { v = u32at(r->at); r->at += 4; } else if (part < 4) { v = u16at(r->at); r->at += 2; } else v = u8at(r->at++); return v; }
/* reads what the next bytes name. whole: also the parts of it that were not asked for */
static u32 from(Run *r, int kind, int part, u32 *whole) {
    u32 v = 0xCDCDCDCD, i;
    switch (kind) {
        case REG: i = u16at(r->at) + rblock; r->at += 2; if (!iomode) v = rreg(i); else if (iomode & 0x80 && iio[iomode & 0x7F]) v = indirect(iio[iomode & 0x7F], i, 0); else { bad |= 8; return 0; } break;
        case PS: i = u8at(r->at++); if ((int)i < r->nps) v = r->ps[i]; else bad |= 16; break;
        case WS: i = u8at(r->at++); v = i == 0x40 ? quot : i == 0x41 ? rest : i == 0x42 ? block : i == 0x43 ? shift_ : i == 0x44 ? 1u << (shift_ & 31) : i == 0x45 ? ~(1u << (shift_ & 31)) : i == 0x46 ? fb_at : i == 0x47 ? attr_ : i == 0x48 ? rblock : (int)i < r->nws ? r->ws[i] : (bad |= 16, v); break;
        case ID: i = u16at(r->at); r->at += 2; v = u32at(i + block); break;
        case FB: i = u8at(r->at++) + fb_at / 4; if (i < SCRATCH) v = scratch[i]; else bad |= 16, v = 0; break;
        case IMM: return plain(r, part);
        default: r->at++; bad |= 8; }
    if (whole) *whole = v; return (v & masks[part]) >> shifts[part];
}
static void into(Run *r, u32 at, int kind, int part, u32 v, u32 whole) {
    u32 i; v = (v << shifts[part] & masks[part]) | (whole & ~masks[part]); i = kind == REG ? u16at(at) + rblock : u8at(at);
    switch (kind) {
        case REG: if (!iomode) wreg(i, i ? v : v << 2); else if (iomode & 0x80 && iio[iomode & 0xFF]) indirect(iio[iomode & 0xFF], i, v); else bad |= 8; break;
        case PS: if ((int)i < r->nps) r->ps[i] = v; else bad |= 16; break;
        case WS: if (i == 0x40) quot = v; else if (i == 0x41) rest = v; else if (i == 0x42) block = v & 0xffff; else if (i == 0x43) shift_ = v & 255; else if (i == 0x44 || i == 0x45) ; else if (i == 0x46) fb_at = v; else if (i == 0x47) attr_ = v & 0xffff; else if (i == 0x48) rblock = v & 0xffff; else if ((int)i < r->nws) r->ws[i] = v; else bad |= 16; break;
        case FB: i += fb_at / 4; if (i < SCRATCH) scratch[i] = v; else bad |= 16; break;
        default: bad |= 8; }
}
static int go(int table, u32 *ps, int nps) {
    static const u8 kinds[] = { REG, PS, WS, FB, PLL, MC }; u32 base = u16at(ctabs + 4 + 2 * table), a, at, d, s, whole, n, op; int k, sp, dp, own; Run r;
    if (!base || deep > 6) { bad |= 32; return 0; } r.ps = ps; r.nps = nps; r.nws = u8at(base + 4); r.start = base; r.at = base + 6; own = (u8at(base + 5) & 0x7F) / 4; memset(r.ws, 0, sizeof r.ws); deep++;
    while (!bad) {
        if (++steps > 5000000 || (!(steps & 1023) && ticks_ms() - t0_ > 3000)) { bad |= 64; break; } op = u8at(r.at++);
        if (op == 0 || op == 91 || op > 126) break;
        /* the ones that work on a place: a group of six (one for each kind of place) for each */
        n = op >= 1 && op <= 54 ? (op - 1) / 6 : op >= 60 && op <= 65 ? 10 : op >= 74 && op <= 79 ? 11 : op >= 84 && op <= 89 ? 12 : op >= 92 && op <= 97 ? 13 : op >= 103 && op <= 108 ? 14 : op >= 109 && op <= 114 ? 15 : op >= 115 && op <= 120 ? 16 : op >= 123 ? op < 125 ? 17 : 18 : 99;
        if (n < 99) {
            k = n >= 17 ? op & 1 ? PS : WS : kinds[n < 9 ? (op - 1) % 6 : (op - (n == 10 ? 60 : n == 11 ? 74 : n == 12 ? 84 : n == 13 ? 92 : n == 14 ? 103 : n == 15 ? 109 : 115))];
            a = u8at(r.at++); if (n == 3 || n == 4 || n == 12) a = (a & 0x38) | first_[a >> 3 & 7] << 6; sp = a >> 3 & 7; dp = parts[sp][a >> 6 & 3]; at = r.at;
            if (n == 0 && !sp) { r.at += k == REG ? 2 : 1; d = 0; whole = 0; } else d = from(&r, k, dp, &whole);
            if (n == 3 || n == 4) s = u8at(r.at++) & 31; else if (n == 12) s = 0; else if (n == 13) { s = plain(&r, sp); d &= s; s = from(&r, a & 7, sp, 0); } else s = from(&r, a & 7, sp, 0);
            switch (n) {
                case 0: d = s; break; case 1: d &= s; break; case 2: case 13: d |= s; break; case 3: d <<= s; break; case 4: d >>= s; break; case 7: d += s; break; case 8: d -= s; break; case 12: d = 0; break; case 14: d ^= s; break;
                case 5: quot = d * s; continue; case 6: quot = s ? d / s : 0; rest = s ? d % s : 0; continue; case 10: equal = d == s; above = d > s; continue; case 11: equal = !(d & s); continue;
                case 15: d = (whole << (s & 31) & masks[dp]) >> shifts[dp]; break; case 16: d = (whole >> (s & 31) & masks[dp]) >> shifts[dp]; break;
                case 17: { u64 x = (u64)d * s; quot = (u32)x; rest = (u32)(x >> 32); } continue; case 18: { u64 x = (u64)rest << 32 | d; if (s) x /= s; else x = 0; quot = (u32)x; rest = (u32)(x >> 32); } continue; }
            into(&r, at, k, dp, d, whole); continue; }
        switch (op) {
            case 55: d = u16at(r.at); r.at += 2; iomode = d ? 0x80 | (int)(d & 0x7F) : 0; break; case 56: case 57: r.at++; iomode = 1; break;
            case 58: rblock = u16at(r.at); r.at += 2; break; case 59: a = u8at(r.at++); fb_at = from(&r, a & 7, a >> 3 & 7, 0); break;
            case 66: a = u8at(r.at++); s = from(&r, a & 7, a >> 3 & 7, 0); while (!bad && u16at(r.at) != 0x5A5A) { if (u8at(r.at) != 0x63) { bad |= 128; break; } r.at++; d = plain(&r, a >> 3 & 7); n = u16at(r.at); r.at += 2; if (d == s) { r.at = r.start + n; goto next; } } r.at += 2; break;
            case 67: case 68: case 69: case 70: case 71: case 72: case 73: n = u16at(r.at); r.at += 2; if (op == 67 || (op == 68 && equal) || (op == 69 && !above && !equal) || (op == 70 && above) || (op == 71 && !above) || (op == 72 && (above || equal)) || (op == 73 && !equal)) r.at = r.start + n; break;
            case 80: n = u8at(r.at++); udelay((int)n * 1000); break; case 81: udelay((int)u8at(r.at++)); break;
            case 82: n = u8at(r.at++); if (u16at(ctabs + 4 + 2 * n)) go((int)n, ps + (own < nps ? own : nps), nps > own ? nps - own : 0); break;
            case 98: case 121: r.at++; break; case 102: n = u8at(r.at++); block = !n ? 0 : n == 255 ? r.start : u16at(dtabs + 4 + 2 * n); break; case 122: r.at += u16at(r.at) + 2; break;
            case 90: case 99: break; default: bad |= 256; }
        next:;
    }
    deep--; return !bad;
}
/* false when this is no such firmware */
int atom_open(u8 *bios, u32 n, volatile u32 *regs, u32 nregs) {
    u32 h, p; static const u8 len[] = { 1, 2, 3, 3, 3, 3, 4, 4, 4, 3 }; rom = bios; rom_n = n; mmio = regs; mmio_n = nregs; bad = equal = above = shift_ = attr_ = 0; h = u16at(0x48); if (u8at(h + 4) != 'A' || u8at(h + 5) != 'T' || u8at(h + 6) != 'O' || u8at(h + 7) != 'M') return 0; ctabs = u16at(h + 30); dtabs = u16at(h + 32); memset(iio, 0, sizeof iio); memset(scratch, 0, sizeof scratch);
    p = u16at(dtabs + 0x32); if (p) { p += 4; while (!bad && u8at(p) == 1) { iio[u8at(p + 1)] = (u16)(p + 2); p += 2; while (!bad && u8at(p) != 9) p += u8at(p) < 9 ? len[u8at(p)] : (bad |= 4, 1); p += 3; } } return !bad && ctabs;
}
int atom_run(int table, u32 *ps, int nps) { bad = block = rblock = fb_at = iomode = quot = rest = 0; deep = steps = 0; t0_ = ticks_ms(); return go(table, ps, nps); }
