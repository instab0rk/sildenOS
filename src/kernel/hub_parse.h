/* Part of hub.c, in a file of its own for tests/host/hub_test.c */
/* Where the numbers are. The description names each field: 0x73 a sensor for motion in three directions, with 453, 454 and 455 for x, y and z; 0xE1 one of the maker's own, "Lenovo Yoga", whose
 * fifth number (548) is the angle of the lid in degrees: 104 as a laptop on the table */
typedef struct { int id, off, size, sign; } Spot; static Spot spot[4];      /* x, y, z, angle */
static int hub_parse(const u8 *p, int n) {
    static const int want[4] = { 0x200453, 0x200454, 0x200455, 0x200548 }; static int off[256]; int i, k, page = 0, lmin = 0, size = 0, count = 0, id = 0, use[16], nu = 0, sensor = 0, depth = 0; memset(off, 0, sizeof off); memset(spot, 0, sizeof spot);
    for (i = 0; i < n; ) {
        int b = p[i], sz = (b & 3) == 3 ? 4 : b & 3, tag = b & 0xfc; u32 v = 0; if (i + 1 + sz > n) break; for (k = 0; k < sz; k++) v |= (u32)p[i + 1 + k] << 8 * k; i += 1 + sz;
        if (tag == 0x04) page = (int)(v & 0xffff); else if (tag == 0x14) lmin = sz == 1 ? (signed char)v : sz == 2 ? (short)v : (int)v; else if (tag == 0x74) size = (int)v; else if (tag == 0x94) count = (int)v; else if (tag == 0x84) id = v & 255;
        else if (tag == 0x08) { if (nu < 16) use[nu++] = sz == 4 ? (int)v : (int)((u32)page << 16 | v); }
        else if (tag == 0xA0) { int u = nu ? use[0] : 0; if (v != 2 && (u == 0x200073 || u == 0x2000E1)) sensor = u; depth++; nu = 0; } else if (tag == 0xC0) { depth--; nu = 0; }
        else if (tag == 0x80) { for (k = 0; k < 4; k++) if (nu && use[0] == want[k] && sensor == (k < 3 ? 0x200073 : 0x2000E1) && !spot[k].size && size > 0 && size <= 32) spot[k].id = id, spot[k].off = off[id], spot[k].size = size, spot[k].sign = lmin < 0; { int more = size > 0 && size <= 64 && count > 0 && count <= 512 ? size * count : 0; if (off[id] < 65536) off[id] += more; } nu = 0; }
        else if (tag == 0x90 || tag == 0xB0) nu = 0;
    }
    return spot[0].size && spot[1].size && spot[2].size && spot[0].id == spot[1].id && spot[1].id == spot[2].id;
}
static int pick(const u8 *r, int len, Spot *s, int *o) {      /* r: the length, the number of the report, what it says */
    u32 v = 0; int i; if (!s->size || r[2] != s->id || s->off + s->size > (len - 3) * 8) return 0; for (i = 0; i < s->size; i++) if (r[3 + ((s->off + i) >> 3)] >> ((s->off + i) & 7) & 1) v |= 1u << i;
    if (s->sign && s->size < 32 && v >> (s->size - 1)) v |= ~0u << s->size; *o = (int)v; return 1;
}
static int hub_take(const u8 *r, int n, int *o) { int len = r[0] | r[1] << 8, i, any = 0; if (len < 4 || len > n) return 0; for (i = 0; i < 4; i++) any |= pick(r, len, &spot[i], &o[i]); return any; }
