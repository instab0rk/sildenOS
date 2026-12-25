/* Pretend hardware for the touchpad driver: a Synopsys DesignWare I2C controller, modelled register by register, which
 * complains about misuse; HID-over-I2C devices behind it; and the GPIO lines they pull low when they have a report.
 * Used by touchpad_test.c on this computer, and by a test kernel in the emulator (touchpad_live.h). */
/* ---- the touchpad: an I2C-HID device ---- */
static const u8 screen_and_mouse[] = {
    /* touch screen collection (report 1) */
    0x05,0x0d, 0x09,0x04, 0xa1,0x01, 0x85,0x01,
      0x09,0x22, 0xa1,0x02, 0x09,0x42, 0x15,0x00, 0x25,0x01, 0x75,0x01, 0x95,0x01, 0x81,0x02, 0x95,0x07, 0x81,0x03,
        0x75,0x08, 0x09,0x51, 0x95,0x01, 0x81,0x02,
        0x05,0x01, 0x26,0xff,0x0f, 0x75,0x10, 0x09,0x30, 0x81,0x02, 0x09,0x31, 0x81,0x02,
      0xc0,
      0x05,0x0d, 0x09,0x54, 0x25,0x7f, 0x75,0x08, 0x95,0x01, 0x81,0x02,
    0xc0,
    /* a mouse collection (report 2), as some touch screens have */
    0x05,0x01, 0x09,0x02, 0xa1,0x01, 0x85,0x02, 0x09,0x01, 0xa1,0x00,
      0x05,0x09, 0x19,0x01, 0x29,0x02, 0x15,0x00, 0x25,0x01, 0x95,0x02, 0x75,0x01, 0x81,0x02, 0x95,0x01, 0x75,0x06, 0x81,0x03,
      0x05,0x01, 0x09,0x30, 0x09,0x31, 0x15,0x81, 0x25,0x7f, 0x75,0x08, 0x95,0x02, 0x81,0x06,
    0xc0, 0xc0 };
static const u8 ptp_and_mouse[] = {
    /* Windows precision touchpad collection (report 1), its features (2, 3) */
    0x05,0x0d, 0x09,0x05, 0xa1,0x01, 0x85,0x01,
      0x09,0x22, 0xa1,0x02, 0x09,0x47, 0x09,0x42, 0x15,0x00, 0x25,0x01, 0x75,0x01, 0x95,0x02, 0x81,0x02, 0x95,0x06, 0x81,0x03,
        0x75,0x08, 0x09,0x51, 0x95,0x01, 0x81,0x02,
        0x05,0x01, 0x15,0x00, 0x26,0xff,0x0f, 0x75,0x10, 0x55,0x0e, 0x65,0x13, 0x09,0x30, 0x35,0x00, 0x46,0x90,0x01, 0x95,0x01, 0x81,0x02,
        0x46,0x13,0x01, 0x09,0x31, 0x81,0x02,
      0xc0,
      0x05,0x0d, 0x55,0x0c, 0x66,0x01,0x10, 0x47,0xff,0xff,0x00,0x00, 0x27,0xff,0xff,0x00,0x00, 0x75,0x10, 0x95,0x01, 0x09,0x56, 0x81,0x02,
      0x09,0x54, 0x25,0x7f, 0x95,0x01, 0x75,0x08, 0x81,0x02,
      0x05,0x09, 0x09,0x01, 0x25,0x01, 0x75,0x01, 0x95,0x01, 0x81,0x02, 0x95,0x07, 0x81,0x03,
      0x05,0x0d, 0x85,0x02, 0x09,0x55, 0x09,0x59, 0x75,0x04, 0x95,0x02, 0x25,0x0f, 0xb1,0x02,
      0x06,0x00,0xff, 0x85,0x03, 0x09,0xc5, 0x15,0x00, 0x26,0xff,0x00, 0x75,0x08, 0x96,0x00,0x01, 0xb1,0x02,
    0xc0,
    /* mouse collection (report 4): two buttons, X, Y, wheel; what the touchpad sends in mouse mode */
    0x05,0x01, 0x09,0x02, 0xa1,0x01, 0x85,0x04, 0x09,0x01, 0xa1,0x00,
      0x05,0x09, 0x19,0x01, 0x29,0x02, 0x15,0x00, 0x25,0x01, 0x95,0x02, 0x75,0x01, 0x81,0x02, 0x95,0x01, 0x75,0x06, 0x81,0x03,
      0x05,0x01, 0x09,0x30, 0x09,0x31, 0x15,0x81, 0x25,0x7f, 0x75,0x08, 0x95,0x02, 0x81,0x06,
      0x09,0x38, 0x95,0x01, 0x81,0x06,
    0xc0, 0xc0,
    /* configuration collection (reports 5, 6): input mode, surface/button switches */
    0x05,0x0d, 0x09,0x0e, 0xa1,0x01,
      0x85,0x05, 0x09,0x22, 0xa1,0x02, 0x09,0x52, 0x15,0x00, 0x25,0x0a, 0x75,0x08, 0x95,0x01, 0xb1,0x02, 0xc0,
      0x09,0x22, 0xa1,0x00, 0x85,0x06, 0x09,0x57, 0x09,0x58, 0x75,0x01, 0x95,0x02, 0x25,0x01, 0xb1,0x02, 0x95,0x06, 0xb1,0x03, 0xc0,
    0xc0 };
static int idle_ff;                                                  /* the Yoga's screen says 04 00 ff ff ... when nothing is there */
typedef struct {
    int addr, present, desc_reg, rdesc_reg, in_reg, cmd_reg; u64 bus; int pin;
    const u8 *rdesc; int rdesc_len;
    u8 desc[30];
    u8 w[32]; int nw, writing, reading_reg;
    const u8 *src; int slen, spos, plain;
    u8 q[16][64]; int ql[16], qh, qt;
    int powered, resets, plain_reads, mode, sw, blob, stubborn; u8 resp[300];
} Hid;
static Hid hids[2], *H = &hids[0]; static int TP;
static Hid *hid_setup(int k, u64 bus, int pin, int addr, int desc_reg, const u8 *rd, int rl) {
    Hid *h = H = &hids[k];
    memset(h, 0, sizeof *h); h->bus = bus; h->pin = pin;
    H->addr = addr; H->present = 1; H->desc_reg = desc_reg; H->rdesc_reg = 2; H->in_reg = 3; H->cmd_reg = 5; H->rdesc = rd; H->rdesc_len = rl;
    { u8 *d = H->desc; int v[15] = { 30, 0x0100, rl, 2, 3, 16, 4, 0, 5, 6, 0x04f3, 0x3195, 0x0001, 0, 0 }, i; for (i = 0; i < 15; i++) { d[i * 2] = v[i]; d[i * 2 + 1] = v[i] >> 8; } }
    return h;
}
static void hid_queue(const u8 *r, int n) { int i; u8 *q = H->q[H->qh]; q[0] = n + 2; q[1] = 0; for (i = 0; i < n; i++) q[2 + i] = r[i]; H->ql[H->qh] = n + 2; H->qh = (H->qh + 1) & 15; }
static int line_low(Hid *h) { return h->qh != h->qt; }
static int hid_waiting(void) { return line_low(H); }
static u8 zero[64];
static void hid_start(int read) {
    H->writing = !read; H->nw = 0; H->spos = 0; H->plain = read;
    if (read) { H->plain_reads++; if (hid_waiting()) { H->src = H->q[H->qt]; H->slen = H->ql[H->qt]; } else if (H == &hids[1] && idle_ff) { static u8 ff[260]; memset(ff, 0xff, sizeof ff); ff[0] = 4; ff[1] = 0; H->src = ff; H->slen = 260; } else { H->src = zero; H->slen = 2; } }
}
static void dw_err2(const char *m) { printf("  FAIL  touchpad: %s\n", m); fails++; }
static void hid_restart(int read) {
    int reg = H->w[0] | H->w[1] << 8;
    H->writing = !read; H->spos = 0; H->plain = 0;
    if (reg == H->desc_reg) H->src = H->desc, H->slen = 30;
    else if (reg == H->rdesc_reg) H->src = H->rdesc, H->slen = H->rdesc_len;
    else if (reg == H->cmd_reg && H->nw == 6 && (H->w[3] & 15) == 2 && (H->w[4] | H->w[5] << 8) == 6) {      /* GET_REPORT */
        int id = H->w[2] & 15; if (H->w[2] >> 4 != 3) dw_err2("GET_REPORT for something else than a feature"); memset(H->resp, 0, sizeof H->resp);
        if (id == 3) { H->blob++; H->resp[0] = 259 & 255; H->resp[1] = 1; H->resp[2] = 3; H->src = H->resp; H->slen = 259; } else { H->resp[0] = 4; H->resp[2] = id; H->src = H->resp; H->slen = 4; }
    } else H->src = zero, H->slen = 0;
}
static void hid_write(u8 b) { if (H->nw < 32) H->w[H->nw++] = b; }
static u8 hid_read(void) { return H->spos < H->slen ? H->src[H->spos++] : 0; }
static void hid_stop(void) {
    if (H->writing && H->nw >= 4 && (H->w[0] | H->w[1] << 8) == H->cmd_reg) {
        int op = H->w[3] & 15, arg = H->w[2];
        if (op == 8) H->powered = arg == 0;
        if (op == 3) {                                              /* SET_REPORT: command, type and number, data register, length, number, data */
            int len = H->w[6] | H->w[7] << 8, id = H->w[8];
            if (arg >> 4 != 3 || (arg & 15) != id || (H->w[4] | H->w[5] << 8) != 6 || len != H->nw - 6 || (id == 5 && len != 4) || (id == 6 && len != 4)) dw_err2("SET_REPORT not as the HID-over-I2C standard says");
            else if (id == 5) { if (H->stubborn) H->stubborn--; else H->mode = H->w[9]; } else if (id == 6) H->sw = H->w[9];
        }
        if (op == 1) { u8 none[1]; H->resets++; H->mode = 0; H->qh = H->qt = 0; hid_queue(none, 0); H->q[0][0] = H->q[0][1] = 0; }   /* the empty report that says reset is done */
    }
    if (H->plain && hid_waiting() && H->src == H->q[H->qt]) H->qt = (H->qt + 1) & 15;   /* that report has been read */
}

/* ---- the I2C controller ---- */
#define DEPTH 16
static u64 gpio_at = 0xFED81500, bus_now;
static int on_bus(u64 a) { return (a >= 0xFEDC2000 && a < 0xFEDC2100) || (a >= 0xFEDC3000 && a < 0xFEDC3100); }
static struct { u32 con, tar, en, mask, abrt_src, raw; u32 tx[DEPTH]; int txn; u8 rx[DEPTH]; int rxn; int in_xfer, dir, errors, xfers, nacks; } dw;
static void dw_err(const char *m) { dw.errors++; printf("  FAIL  I2C controller: %s\n", m); fails++; }
static void dw_step(void) {
    u32 c; int read;
    if (!dw.en || !dw.txn) return;
    c = dw.tx[0]; memmove(dw.tx, dw.tx + 1, --dw.txn * 4); read = c >> 8 & 1;
    if (!dw.in_xfer) {
        dw.in_xfer = 1; dw.dir = read; dw.xfers++;
        { int k; Hid *f = 0; for (k = 0; k < 2; k++) if (hids[k].present && hids[k].bus == bus_now && hids[k].addr == (int)(dw.tar & 0x3ff)) f = &hids[k];
          if (!f) { dw.raw |= 0x40; dw.abrt_src = 1; dw.txn = 0; dw.in_xfer = 0; dw.nacks++; return; }
          H = f; }
        hid_start(read);
    } else if (read != dw.dir || (c >> 10 & 1)) { dw.dir = read; hid_restart(read); }
    if (read) { if (dw.rxn == DEPTH) dw_err("receive FIFO overrun (the driver asked for more than fits)"); else dw.rx[dw.rxn++] = hid_read(); }
    else hid_write(c & 0xff);
    if (c >> 9 & 1) { hid_stop(); dw.in_xfer = 0; }
}
static u32 regs[2][64]; static const u32 fw_regs[2][64] = { { [0] = 0x65, [1] = 0x2c, [5] = 600, [6] = 700, [7] = 140, [8] = 250, [12] = 0, [14] = 0, [15] = 3, [31] = 45 }, { [0] = 0x65, [1] = 0x0a, [5] = 601, [6] = 701, [7] = 141, [8] = 251, [15] = 3, [31] = 46 } };
#define REGS regs[bus_now == 0xFEDC3000]
static int regs_as_fw(int k) { return !memcmp(regs[k], fw_regs[k], sizeof regs[k]); }
static u32 dw_rd(int o) {
    if (ctl_dead()) return 0xffffffff;
    dw_step();
    switch (o) {
    case 0xfc: return 0x44570140;
    case 0xf4: return (DEPTH - 1) << 16 | (DEPTH - 1) << 8 | 0x2f;
    case 0xf8: return 0x3131312a;
    case 0x9c: return dw.en;
    case 0x6c: return dw.en;
    case 0x70: return (dw.txn || dw.in_xfer ? 1 : 0) | (dw.txn ? 0 : 4) | (dw.rxn ? 8 : 0);
    case 0x74: return dw.txn;
    case 0x78: return dw.rxn;
    case 0x10: { u8 b; if (!dw.rxn) { dw_err("read DATA with nothing received"); return 0; } b = dw.rx[0]; memmove(dw.rx, dw.rx + 1, --dw.rxn); return b; }
    case 0x34: return dw.raw;
    case 0x40: dw.raw = 0; return 0;
    case 0x54: dw.raw &= ~0x40u; return 0;
    case 0x80: return dw.abrt_src;
    default: return o < 0x100 ? REGS[o / 4] : 0;
    }
}
static void dw_wr(int o, u32 v) {
    dw_step();
    if (o == 0 || o == 4 || (o >= 0x14 && o <= 0x20) || o == 0x30 || o == 0x38 || o == 0x3c || o == 0x7c) REGS[o / 4] = v;
    switch (o) {
    case 0x6c: dw.en = v & 1; if (!dw.en) { dw.txn = dw.rxn = 0; dw.in_xfer = 0; } break;
    case 0x10: if (!dw.en) dw_err("DATA written while switched off"); else if (dw.txn == DEPTH) dw_err("transmit FIFO overrun"); else dw.tx[dw.txn++] = v; break;
    case 0x00: if (dw.en) dw_err("CON changed while running"); dw.con = v; break;
    case 0x04: if (dw.en) dw_err("TAR changed while running"); dw.tar = v; break;
    case 0x14: case 0x18: case 0x1c: case 0x20: case 0x7c: if (dw.en) dw_err("timing changed while running"); break;
    default: break;
    }
}
static u32 gpio_[256]; static u32 *gpio_cfg(int n) { return &gpio_[n & 255]; }                     /* stored so that 0 means: interrupt enabled, as firmware leaves it */
static u32 mrd(u64 a) {
    int k;
    if (on_bus(a)) { if ((a & ~0xfffull) != bus_now && dw.in_xfer) dw_err("switched controllers in the middle of a transfer"); bus_now = a & ~0xfffull; return dw_rd((int)(a - bus_now)); }
    if (a >= gpio_at && a < gpio_at + 0x400 && !(a & 3)) { u32 v = gpio_cfg((int)(a - gpio_at) / 4)[0] ^ 0x1800; for (k = 0; k < 2; k++) if (hids[k].bus && a == gpio_at + hids[k].pin * 4 && line_low(&hids[k])) return v; return v | 1 << 16; }      /* active low */
    printf("  FAIL  read from an address nobody is at: %llx\n", (unsigned long long)a); fails++; return ~0u;
}
static void mwr(u64 a, u32 v) {
    if (on_bus(a)) { bus_now = a & ~0xfffull; dw_wr((int)(a - bus_now), v); return; }
    if (a >= gpio_at && a < gpio_at + 0x400 && !(a & 3)) { *gpio_cfg((int)(a - gpio_at) / 4) = (v & 0x1800) ^ 0x1800; return; }
    printf("  FAIL  write to an address nobody is at: %llx\n", (unsigned long long)a); fails++;
}

