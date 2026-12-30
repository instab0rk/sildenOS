/* The sensor hub of some laptops: the keyboard controller, speaking HID over I2C (ENES6243 in Lenovo's Yoga 6). touchpad.c finds it in ACPI. It has a bus of its own, which nobody else
 * uses here, so this file keeps its own few lines for the bus and does not get in the way of touch, which reads in an interrupt. Used by fold.c */
#include "kernel.h"
int touch_hub(u64 *base, int *addr, int *reg, int *pin); int touch_hub_power(void);
static u64 bus; static int addr, desc_reg, pin, txd = 8, rxd = 8, state; static char why[100] = "not looked yet";      /* state: 0 not looked, 1 answers, 2 none */
static u16 in_reg, max_in, cmd_reg, data_reg, desc_len, rep_reg; static u8 *desc;
enum { CON = 0x00, TAR = 0x04, DATA = 0x10, SS_HC = 0x14, SS_LC = 0x18, FS_HC = 0x1c, FS_LC = 0x20, MASK = 0x30, RAW = 0x34, RX_TL = 0x38, TX_TL = 0x3c, CLR = 0x40, CLR_ABRT = 0x54, ENABLE = 0x6c, STATUS = 0x70, TXFLR = 0x74, RXFLR = 0x78, HOLD = 0x7c, ABRT = 0x80, EN_ST = 0x9c, PARAM = 0xf4, TYPE = 0xfc };
static u32 rd(int o) { return *(volatile u32 *)(bus + o); }
static void wr(int o, u32 v) { *(volatile u32 *)(bus + o) = v; }
static int on(int v) { int i; wr(ENABLE, v); for (i = 0; i < 400; i++) { if ((int)(rd(EN_ST) & 1) == v) return 1; udelay(25); } return 0; }
/* writes wl bytes, then reads rl bytes. 1 done, 0 nobody there or no answer in time */
static int xfer(const u8 *w, int wl, u8 *r, int rl) {
    int put = 0, got = 0, all = wl + rl, i; u64 end = ticks_ms() + 40 + all / 7; if (!on(0)) return 0; wr(TAR, addr); (void)rd(CLR); (void)rd(CLR_ABRT); if (!on(1)) return 0;
    while (got < rl || put < all) {
        if (rd(RAW) & 0x40 || ticks_ms() > end) { on(0); return 0; }
        while (put < all && (int)rd(TXFLR) < txd && put - wl - got < rxd - 1) { u32 c = put < wl ? w[put] : 0x100 | (put == wl && wl ? 0x400 : 0); if (put == all - 1) c |= 0x200; wr(DATA, c); put++; }
        while (got < rl && rd(RXFLR)) r[got++] = (u8)rd(DATA);
    }
    for (i = 0; i < 2000 && (rd(STATUS) & 5) != 4; i++) { if (rd(RAW) & 0x40) break; udelay(5); }
    i = !(rd(RAW) & 0x40); on(0); return i;
}
static int cmd(int op, int arg) { u8 b[4]; b[0] = (u8)cmd_reg; b[1] = cmd_reg >> 8; b[2] = arg; b[3] = op; return xfer(b, 4, 0, 0); }
/* type 1 input, 3 feature. The answer: two bytes of length, the number, what it says */
int hub_get(int type, int id, u8 *o, int n) { u8 b[7]; int k = 0; b[k++] = (u8)cmd_reg; b[k++] = cmd_reg >> 8; b[k++] = type << 4 | (id < 15 ? id : 15); b[k++] = 2; if (id >= 15) b[k++] = id; b[k++] = (u8)data_reg; b[k++] = data_reg >> 8; return xfer(b, k, o, n); }
#include "hub_parse.h"
static int start(void *a) {
    u8 b[2], d[30]; u32 p; int i; if (!touch_hub(&bus, &addr, &desc_reg, &pin)) { strcpy(why, "none"); return 0; } if (!mapped(bus)) { strcpy(why, "its bus is not in the map"); return 0; }
    if (rd(TYPE) != 0x44570140 && (!touch_hub_power() || rd(TYPE) != 0x44570140)) { sprintf(why, "its bus does not answer (%08x)", rd(TYPE)); return 0; }
    p = rd(PARAM); if (p && p != 0xffffffff) txd = (p >> 16 & 255) + 1, rxd = (p >> 8 & 255) + 1; if (!on(0)) { strcpy(why, "its bus does not stop"); return 0; }
    wr(SS_HC, 642); wr(SS_LC, 749); wr(FS_HC, 135); wr(FS_LC, 240); if (!(rd(HOLD) & 0xffff)) wr(HOLD, 45); wr(CON, 1 | 2 << 1 | 1 << 5 | 1 << 6); wr(MASK, 0); wr(RX_TL, 0); wr(TX_TL, 0);
    b[0] = (u8)desc_reg; b[1] = desc_reg >> 8; for (i = 0; i < 3 && !xfer(b, 2, d, 30); i++) sleep_ms(20); if (i == 3) { strcpy(why, "it does not answer"); return 0; }
    if (d[0] != 30 || d[1]) { sprintf(why, "it says something else (%02x %02x %02x %02x)", d[0], d[1], d[2], d[3]); return 0; }
    desc_len = d[4] | d[5] << 8; rep_reg = d[6] | d[7] << 8; in_reg = d[8] | d[9] << 8; max_in = d[10] | d[11] << 8; cmd_reg = d[16] | d[17] << 8; data_reg = d[18] | d[19] << 8;
    klog("hub: HID device %02x%02x:%02x%02x, description %d bytes, input up to %d\n", d[21], d[20], d[23], d[22], desc_len, max_in); if (!desc_len || desc_len > 8192 || max_in > 512) { strcpy(why, "its description makes no sense"); return 0; }
    cmd(8, 0); sleep_ms(5); cmd(1, 0); sleep_ms(60); { u8 r[2]; xfer(0, 0, r, 2); }
    desc = calloc(1, desc_len + 1); b[0] = (u8)rep_reg; b[1] = rep_reg >> 8; if (!desc || !xfer(b, 2, desc, desc_len)) { strcpy(why, "it does not describe itself"); return 0; }
    if (!hub_parse(desc, desc_len)) { strcpy(why, "it feels no motion"); return 0; } strcpy(why, "in the keyboard controller"); return 1;
}
static int ask(void *o) { u8 r[64]; int ok; memset(r, 0, sizeof r); ok = hub_get(1, spot[0].id, r, 64) && hub_take(r, 64, o); if (ok && spot[3].size && spot[3].id != spot[0].id) { memset(r, 0, sizeof r); if (hub_get(1, spot[3].id, r, 64)) hub_take(r, 64, o); } return ok; }
const char *hub_why(void) { return why; }
/* x, y, z in thousandths of what pulls down, and the angle of the lid, or -1. About a millisecond */
int hub_read(int *o) { static int bad; int r; if (state != 1) return 0; r = guarded(ask, o, "the sensor hub"); if (r == 1) { bad = 0; return 1; } if (r == -1000 || ++bad >= 20) state = 2, strcpy(why, "it stopped answering"), klog("hub: it stopped answering\n"); return 0; }
int hub_start(void) { u64 b; int x, y, z; if (!state && !touch_hub(&b, &x, &y, &z)) return 0; if (!state) state = guarded(start, 0, "the sensor hub") == 1 ? 1 : 2; return state == 1; }
/* 'monitor turn hub': all it says, for writing the part that understands it */
static int report(void *a) {
    int i, k, n, id, seen[256]; u8 r[512]; memset(seen, 0, sizeof seen); printf("description, %d bytes:", desc_len); for (i = 0; i < desc_len; i++) printf(i % 64 ? "%02x" : "\n%02x", desc[i]); printf("\n");
    for (i = 0; i < desc_len; i += 1 + ((desc[i] & 3) == 3 ? 4 : desc[i] & 3)) if ((desc[i] & 0xfc) == 0x84) seen[desc[i + 1]] = 1;
    for (id = 0; id < 256; id++) for (k = 1; k < 4 && seen[id]; k += 2) { memset(r, 0, 64); if (!hub_get(k, id, r, 64)) { printf("%s %d: no\n", k == 1 ? "input" : "feature", id); continue; } n = r[0] | r[1] << 8; printf("%s %d, %d:", k == 1 ? "input" : "feature", id, n); for (i = 2; i < n && i < 64; i++) printf(" %02x", r[i]); printf("\n"); }
    for (k = 0; k < 12; k++) { if (!xfer(0, 0, r, max_in < 64 ? max_in : 64)) { printf("nothing read\n"); break; } n = r[0] | r[1] << 8; printf("said by itself %d:", n); for (i = 2; i < n && i < 40; i++) printf(" %02x", r[i]); printf("\n"); sleep_ms(80); }
    return 1;
}
void hub_report(void) { hub_start(); printf("sensor hub: %s (bus %llx, address %02x, register %d, pin %d)\n", why, (unsigned long long)bus, addr, desc_reg, pin); if (state == 1) guarded(report, 0, "the sensor hub"); }
