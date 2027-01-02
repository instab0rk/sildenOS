/* Wi-Fi: MediaTek MT7921 (PCI 14c3:7961 and 14c3:0608, "Filogic 330", AMD RZ608) and MT7902 (14c3:7902, on desktop boards), which differs in its
 * firmware and in how its rings are numbered: commands go to ring 15, and all events come to one ring.
 *
 * Ported from the Linux mt76 driver (BSD-3-Clause-Clear, Copyright (C) 2020 MediaTek Inc., Felix Fietkau,
 * Lorenzo Bianconi): register map, DMA rings, firmware download, MCU messages, TX/RX descriptors.
 * The card runs MediaTek's own firmware (/system/firmware, redistributable, see LICENSE-mediatek.txt); this file
 * talks to it. The 802.11 station side (scan, join, WPA2-Personal) is written here, in place of mac80211 and
 * wpa_supplicant, and only does what a laptop at home needs: one network, WPA2-PSK with CCMP, or open.
 *
 * Every step is written to /system/wifi.log, so a failure on real hardware can be read afterwards.
 */
#include "net.h"
#include "wpa.h"
#include "fiber.h"

/* ================================================================ log */
static char wl[48 * 1024]; static int wln;
static void wlog(const char *f, ...) {
    char b[400]; va_list ap; int n;
    va_start(ap, f); n = vsnprintf(b, sizeof b, f, ap); va_end(ap);
    if (n < 0) return; if (n > (int)sizeof b - 1) n = sizeof b - 1;
    klog("wifi: %s", b);
    if (wln + n + 12 >= (int)sizeof wl) { memmove(wl, wl + sizeof wl / 2, wln - sizeof wl / 2); wln -= sizeof wl / 2; }
    wln += snprintf(wl + wln, sizeof wl - wln, "%6d ", (int)ticks_ms()); memcpy(wl + wln, b, n); wln += n;
}
char *wifi_logged(void) { char *t = malloc(wln + 1); if (t) memcpy(t, wl, wln), t[wln] = 0; return t; }      /* /proc/sildenos/wifi (lx.c) */
static u64 log_due; static void log_save(void) { if (fib_on()) { log_due = ticks_ms() + 4000; return; } log_due = 0; if (!sys.readonly) write_file("/system/wifi.log", wl, wln); }      /* in the background: a little later, once */

/* ================================================================ PCI */
typedef struct {
    void *PollMem, *PollIo;
    EFI_STATUS (*MemRead)(void *, int w, int bar, u64 off, u64 n, void *buf);
    EFI_STATUS (*MemWrite)(void *, int w, int bar, u64 off, u64 n, void *buf);
    void *IoRead, *IoWrite;
    EFI_STATUS (*PciRead)(void *, int w, u32 off, u64 n, void *buf);
    EFI_STATUS (*PciWrite)(void *, int w, u32 off, u64 n, void *buf);
    void *CopyMem;
    EFI_STATUS (*Map)(void *, int op, void *host, u64 *bytes, u64 *dev, void **mapping);
    EFI_STATUS (*Unmap)(void *, void *mapping);
    EFI_STATUS (*AllocateBuffer)(void *, int type, int memtype, u64 pages, void **host, u64 attr);
    EFI_STATUS (*FreeBuffer)(void *, u64 pages, void *host);
    void *Flush;
    EFI_STATUS (*GetLocation)(void *, u64 *seg, u64 *bus, u64 *dev, u64 *fn);
    EFI_STATUS (*Attributes)(void *, int op, u64 attr, u64 *result);
} PCIIO;
#define G_PCIIO {0x4cf5b200,0x68b8,0x4ca5,{0x9e,0xec,0xb2,0x3e,0x3f,0x50,0x02,0x9a}}

static PCIIO *pci; static u16 pci_dev_id; static int is7902(void) { return pci_dev_id == 0x7902; } static const char *card_name(void) { return is7902() ? "MT7902" : "MT7921"; }
static u64 pci_bus, pci_slot, pci_fn;
static u8 *dma_host; static u64 dma_dev, dma_size, dma_used; static void *dma_map;

static u32 raw_rd(u32 off) { u32 v = 0xffffffff; pci->MemRead(pci, 2, 0, off, 1, &v); return v; }
static void raw_wr(u32 off, u32 v) { pci->MemWrite(pci, 2, 0, off, 1, &v); }

/* chip addresses -> offsets in BAR 0 (fixed windows, else the movable "L1" window) */
static const u32 fixed_map[][3] = {
    { 0x820d0000, 0x30000, 0x10000 }, { 0x820ed000, 0x24800, 0x00800 }, { 0x820e4000, 0x21000, 0x00400 }, { 0x820e7000, 0x21e00, 0x00200 },
    { 0x820eb000, 0x24200, 0x00400 }, { 0x820e2000, 0x20800, 0x00400 }, { 0x820e3000, 0x20c00, 0x00400 }, { 0x820e5000, 0x21400, 0x00800 },
    { 0x00400000, 0x80000, 0x10000 }, { 0x00410000, 0x90000, 0x10000 }, { 0x40000000, 0x70000, 0x10000 }, { 0x54000000, 0x02000, 0x01000 },
    { 0x55000000, 0x03000, 0x01000 }, { 0x58000000, 0x06000, 0x01000 }, { 0x59000000, 0x07000, 0x01000 }, { 0x7c000000, 0xf0000, 0x10000 },
    { 0x7c020000, 0xd0000, 0x10000 }, { 0x7c060000, 0xe0000, 0x10000 }, { 0x80020000, 0xb0000, 0x10000 }, { 0x81020000, 0xc0000, 0x10000 },
    { 0x820c0000, 0x08000, 0x04000 }, { 0x820c8000, 0x0c000, 0x02000 }, { 0x820cc000, 0x0e000, 0x01000 }, { 0x820cd000, 0x0f000, 0x01000 },
    { 0x74030000, 0x10000, 0x10000 }, { 0x820ce000, 0x21c00, 0x00200 }, { 0x820cf000, 0x22000, 0x01000 }, { 0x820e0000, 0x20000, 0x00400 },
    { 0x820e1000, 0x20400, 0x00200 }, { 0x820e9000, 0x23400, 0x00200 }, { 0x820ea000, 0x24000, 0x00200 }, { 0x820ec000, 0x24600, 0x00200 },
};
#define HIF_REMAP_L1 0xfe24c
static u32 xlate(u32 a) {
    int i;
    if (a < 0x100000) return a;
    for (i = 0; i < (int)(sizeof fixed_map / sizeof *fixed_map); i++)
        if (a >= fixed_map[i][0] && a - fixed_map[i][0] <= fixed_map[i][2]) return fixed_map[i][1] + (a - fixed_map[i][0]);
    raw_wr(HIF_REMAP_L1, (raw_rd(HIF_REMAP_L1) & ~0xffffu) | (a >> 16));   /* move the window */
    raw_rd(HIF_REMAP_L1);
    return 0x40000 + (a & 0xffff);
}
static u32 rd(u32 a) { return raw_rd(xlate(a)); }
static void wr(u32 a, u32 v) { raw_wr(xlate(a), v); }
static void rmw(u32 a, u32 mask, u32 v) { u32 o = xlate(a); raw_wr(o, (raw_rd(o) & ~mask) | v); }
static void setb(u32 a, u32 v) { rmw(a, 0, v); }
static void clrb(u32 a, u32 v) { rmw(a, v, 0); }
/* Waiting for the card. In the background (a fiber, see wifi_tick) everything else goes on meanwhile: short waits hold the main core for
 * 0.3 milliseconds at most, longer ones not at all. After a turn of the others the time may be over, so the card is always asked once more then. */
static void rest(int us) { static u64 turn; if (!fib_on()) { drowse(us); return; } if (rdtsc_() - turn < tsc_ms() * 3 / 10) { drowse(us > 100 ? 100 : us); return; } fib_sleep(ticks_ms() + 1); turn = rdtsc_(); }
static void doze(int ms) { if (fib_on()) fib_sleep(ticks_ms() + ms); else sleep_ms(ms); }
static void snooze(void) { if (fib_on()) fib_sleep(ticks_ms() + 2); else drowse(1000); }
#define WAIT(done, ms) { u64 end_ = ticks_ms() + (ms); for (;;) { int late_ = ticks_ms() >= end_; rx_poll(); if ((done) || late_) break; snooze(); } }
static int poll(u32 a, u32 mask, u32 want, int ms) { u64 end = ticks_ms() + ms; for (;;) { int late = ticks_ms() > end; if ((rd(a) & mask) == want) return 1; if (late) return 0; rest(200); } }

/* registers (mt792x_regs.h, mt7921/regs.h) */
#define WFDMA0(o)           (0xd4000 + (o))
#define WFDMA0_RST          WFDMA0(0x100)
#define MCU_CMD             WFDMA0(0x1f0)                       /* what the card's processor wants from us; bit 0: it has something for us and is asleep */
#define MCU2HOST_SW_INT_ENA WFDMA0(0x1f4)
#define WFDMA0_HOST_INT_STA WFDMA0(0x200)
#define WFDMA0_HOST_INT_ENA WFDMA0(0x204)
#define WFDMA0_GLO_CFG      WFDMA0(0x208)
#define WFDMA0_RST_DTX_PTR  WFDMA0(0x20c)
#define WFDMA0_GLO_CFG_EXT0 WFDMA0(0x2b0)
#define WFDMA0_PRI_DLY_INT  WFDMA0(0x2f0)
#define TX_RING_BASE        WFDMA0(0x300)
#define RX_RING_BASE        WFDMA0(0x500)
#define DMASHDL_SW_CONTROL  0x7c026004
#define WFDMA_DUMMY_CR      0x54000120
#define CONN_ON_LPCTL       0x7c060010
#define CONN_ON_MISC        0x7c0600f0
#define TOP_LPCR_HOST_BAND0 0x18060010
#define WFSYS_SW_RST_B      0x18000140
#define HW_CHIPID           0x70010200
#define RGU_WF_SUBSYS_RST   0x70002600                           /* bit 0: everything of Wi-Fi in the chip begins anew (Linux does that for the same chips at USB) */
#define HW_EMI_CTL          0x18011100                           /* bit 1: the way to the chip's own memory is protected while a part sleeps (Linux sets it for the MT7925) */
#define HW_REV              0x70010204
#define PCIE_MAC_INT_ENABLE 0x10188
#define PCIE_MAC_PM         0x10194
#define SWDEF_MODE          0x41f23c
#define MDP_DCR0            0x820cd000
#define MDP_DCR1            0x820cd004
#define WTBL_UPDATE         0x820d4230
#define GLO_TX_DMA_EN (1u << 0)
#define GLO_TX_BUSY   (1u << 1)
#define GLO_RX_DMA_EN (1u << 2)
#define GLO_RX_BUSY   (1u << 3)

/* ================================================================ DMA memory and rings */
static void *dalloc(u64 n) { void *p; dma_used = (dma_used + 63) & ~63ull; if (dma_used + n > dma_size) return 0; p = dma_host + dma_used; dma_used += n; memset(p, 0, n); return p; }
static u32 dmaa(void *p) { return (u32)(dma_dev + ((u8 *)p - dma_host)); }

#define DMA_DONE  (1u << 31)
#define LAST_SEC0 (1u << 30)
typedef struct { u32 regs; int n, head, tail, queued, bsz; volatile u32 *d; u8 **buf; } Ring;
static Ring t0, t16, t17, r0, r2, r4;      /* data, firmware download, commands; events, data, events after start */

static int ring_init(Ring *r, u32 regs, int n, int bsz, int rx) {
    int i;
    r->regs = regs; r->n = n; r->bsz = bsz; r->head = r->tail = r->queued = 0;
    if (!(r->d = dalloc(n * 16)) || !(r->buf = malloc(n * sizeof(u8 *)))) return 0;
    for (i = 0; i < n; i++) { if (!(r->buf[i] = dalloc(bsz))) return 0; r->d[i * 4 + 1] = DMA_DONE; }
    raw_wr(regs + 8, 0); raw_wr(regs + 12, 0);                   /* cpu and dma index */
    raw_wr(regs + 4, n); raw_wr(regs, dmaa((void *)r->d));
    r->head = r->tail = raw_rd(regs + 12) < (u32)n ? raw_rd(regs + 12) : 0;
    if (rx) {                                                     /* hand the card all buffers but one */
        for (i = 0; i < n - 1; i++) { int k = (r->head + i) % n; r->d[k * 4] = dmaa(r->buf[k]); r->d[k * 4 + 2] = 0; r->d[k * 4 + 3] = 0; r->d[k * 4 + 1] = (u32)bsz << 16; }
        r->queued = n - 1; r->head = (r->head + n - 1) % n;
        raw_wr(regs + 8, r->head);
    }
    return 1;
}
static void tx_clean(Ring *r) { u32 di; if (!r->queued) return; di = raw_rd(r->regs + 12); if (di >= (u32)r->n) return; while (r->tail != (int)di && r->queued) { r->tail = (r->tail + 1) % r->n; r->queued--; } }
/* put one buffer (already in r->buf[head]) on the ring */
static int tx_kick(Ring *r, int len) {
    int h = r->head;
    r->d[h * 4] = dmaa(r->buf[h]); r->d[h * 4 + 2] = 0; r->d[h * 4 + 3] = 0;
    r->d[h * 4 + 1] = ((u32)len << 16) | LAST_SEC0;
    __asm__ volatile("mfence" ::: "memory");
    r->head = (h + 1) % r->n; r->queued++;
    raw_wr(r->regs + 8, r->head);
    return 1;
}
static u8 *tx_slot(Ring *r) {                                    /* next free buffer, waiting briefly if the ring is full */
    u64 end = ticks_ms() + 500;
    for (;;) { int late = ticks_ms() > end; tx_clean(r); if (r->queued < r->n - 2) return r->buf[r->head]; if (late) return 0; rest(100); }
}

/* ================================================================ state */
#define WCID_AP  1
#define WCID_OWN 19                         /* MT792x_WTBL_RESERVED - interface 0 */
static struct {
    int up; char why[120]; u8 mac[6]; u32 chip, rev; char fwver[40];
    int scanning, scan_done;
    int roc_granted;
    /* the network we use */
    int state;                              /* 0 idle, 1 joining, 2 associated, 3 ready (keys in place or open) */
    u8 bssid[6]; char ssid[33]; int ssid_len, chan, band, aid; u16 basic; int rates[16], nrates; u16 bint; int dtim;
    int auth_seen, auth_status, assoc_seen, assoc_status;
    int secure, ptk_in, rssi; u64 last_rx, connected_at;
    int vht, he, width, center; u32 vht_cap, he_op, rate, frees; u16 vht_rx, vht_tx, he_rx; u8 he_mac[6], he_phy[11], color;      /* 802.11ac and ax, wifi_fast.h. width: 0 20 MHz, 1 40, 2 80 */
    int ht, wmm; u16 ht_cap; u8 ht_ampdu, ht_mcs[10];   /* 802.11n towards the access point (both sides' abilities combined) */
    u64 bl_at; int bl_probed;               /* firmware said the beacons stopped: are they really gone? */
    int in_fw;                              /* the firmware has a station entry for the access point */
    u32 rxn, txn;                           /* data frames this connection */
    int lost; char lost_why[80];
} W;
static u32 want_any;      /* a bit for each number under which the command was sent */
static u8 resp[2048]; static int resp_len, want_seq, got_resp, seqn, in_mcu;

static u8 eapol_pend[600]; static int eapol_len;

/* ================================================================ scan results */
typedef struct { u8 bssid[6]; char ssid[33]; int ssid_len, chan, rssi, privacy, wpa1, rsn, psk, sae, psk256, mfpr, group, pairwise_ccmp; u8 rsn_ie[80]; int rsn_len; u8 rates[16]; int nrates; u16 bint; u64 seen;
    int ht, wmm, dtim; u16 ht_cap; u8 ht_ampdu, ht_mcs[10];
    int second, vht, vht_width, he; u32 vht_cap, he_op; u16 vht_rx, vht_tx, he_rx; u8 he_mac[6], he_phy[11], color; } Bss;
static Bss bss[64]; static int nbss;

/* ================================================================ MCU (firmware) messages */
enum { K_MCU, K_EXT, K_CE, K_UNI };
static void rx_poll(void); static int own_driver(void); static u32 wakes;      /* how many signs of the card were answered */ static int halted; static u64 ran;      /* halted: bits 1 to 3 of MCU_CMD (in Linux: stop DMA, reset): its program has an error and takes no command any more, so nobody waits for answers. ran: since when it runs */
#ifndef WIFI_TEST                           /* tests/host/wifi_test.c puts a pretend card and access points here */
static int mcu_send(int kind, int id, int ext, int query, const void *data, int len, int wait) {
    Ring *r = (kind == K_MCU && id == 0xee) ? &t16 : &t17;
    static int deaf; u8 *m; int hl = 0, tot, seq, sent = 0, first = 0; u64 end, t0 = ticks_ms(); want_any = 0;
    /* An MT7902 often does not hear a command, above all the first ones after its start, and answers the same one at once when it comes again. So nobody waits three seconds for it: it is sent again, up to eight times. deaf: that has happened
     * since the card was started, and then the next time comes sooner. An answer to any of them is good */
    if (kind == K_MCU && id == 0x10) deaf = 0; if (halted) return -2;
    again: m = tx_slot(r);
    if (!m) { wlog("command %d/%x: ring full\n", kind, id); return -2; }
    seq = ++seqn & 15; if (!seq) seq = ++seqn & 15;
    if (id == 0xee && kind == K_MCU) { memcpy(m, data, len); tot = len; }      /* firmware data: no header */
    else {
        hl = kind == K_UNI ? 48 : 64; tot = hl + len;
        memset(m, 0, hl); memcpy(m + hl, data, len);
        *(u32 *)m = (u32)tot | (2u << 23) | (0x20u << 25);       /* TX_BYTES, PKT_FMT=CMD, Q_IDX=MCU port 0 */
        *(u32 *)(m + 4) = (1u << 31) | (1u << 16);                /* long format, header format CMD */
        *(u16 *)(m + 32) = tot - 32;
        if (kind == K_UNI) { *(u16 *)(m + 34) = id; m[37] = 0xa0; m[39] = seq; m[42] = 0; m[43] = 7; }
        else {
            *(u16 *)(m + 34) = 0x8000;                             /* PQ_ID: MCU port, queue 0x20 */
            m[36] = kind == K_EXT ? 0xed : id; m[37] = 0xa0; m[39] = seq;
            m[41] = kind == K_EXT ? ext : 0;
            m[38] = (kind == K_EXT || kind == K_CE) ? (query ? 0 : 1) : 3;
            m[42] = 0; m[43] = kind == K_EXT;
        }
    }
    want_seq = wait ? seq : 0; if (!sent++) got_resp = 0, first = seq; if (wait) want_any |= 1u << seq;
    tx_kick(r, tot);
    if (!wait) return 0;
    end = ticks_ms() + (!is7902() ? 3000 : deaf ? 200 : kind == K_MCU && id == 0x10 ? 100 : 500); in_mcu++;      /* a card that is awake answers most of them in 10 ms */
    for (;;) { int late = ticks_ms() >= end; rx_poll(); if (got_resp || late || halted) break; rest(50); }
    in_mcu--; want_seq = 0; if (halted && !got_resp) return -2; if (!got_resp && is7902() && sent < 8 && ticks_ms() - t0 < 4000) { deaf = 1; if (sent == 2 || sent == 5) { int ok = own_driver(); wlog("command %d/%02x/%02x: still no answer; the card is woken: %s, signs %u, queue %u of ours and %u taken, state %08x\n", kind, id, ext, ok ? "done" : "it does not", wakes, raw_rd(r->regs + 8), raw_rd(r->regs + 12), rd(CONN_ON_MISC)); } goto again; }
    if (got_resp && sent > 1) wlog("command %d/%02x/%02x: answered after %d times, %d ms; the answer was to number %d\n", kind, id, ext, sent, (int)(ticks_ms() - t0), ((resp[29] - first + 15) % 15) + 1);
    if (!got_resp) { wlog("command %d/%02x/%02x: no answer (seq %d)\n", kind, id, ext, seq); return -1; }
    if (kind == K_MCU && (id == 0x10 || id == 0x07)) return resp_len > 32 ? resp[32] : -3;       /* patch semaphore, patch finish */
    if (kind == K_UNI && resp_len >= 44) { u32 st = *(u32 *)(resp + 40); if (resp[36] != (u8)id) return 0; if (st) wlog("command uni %02x: firmware status %x\n", id, st); return st ? -4 : 0; }
    if (kind == K_CE && id == 0xc0 && query && resp_len >= 44) return (int)*(u32 *)(resp + 40);
    return 0;
}
#else
static int mcu_send(int kind, int id, int ext, int query, const void *data, int len, int wait);
static int tx80211(const u8 *f, int len, int wcid, int fixed, int protect);
#endif

#include "wifi_fast.h"

/* ================================================================ receive */
static void scan_add(const u8 *f, int len, int chan, int rssi);
static void mgmt_rx(const u8 *f, int len, int chan, int rssi);
static void data_rx(const u8 *f, int len, int hdr_trans, int decrypted, int amsdu);
enum { NTX = 256 }; static u8 tx_out[NTX]; static u64 tx_when[NTX];      /* the card still needs this buffer */
static void tx_free(const u8 *p, int len) { int i, n = *(u16 *)(p + 2) & 0x3ff; for (i = 0; i < n && 12 + i * 4 <= len; i++) { u32 v = *(u32 *)(p + 8 + i * 4); if (v >> 31) n++; else if ((v >> 16 & 0x7fff) < NTX) tx_out[v >> 16 & 0x7fff] = 0, W.frees++; } }
static int dbg_lines;
static void mcu_event(const u8 *p, int len) {
    int eid = p[28], seq = p[29], opt = p[30], ext = p[32];
    if (len < 36) return;
    if (opt & 4) {                                                /* unsolicited "unified" event */
        if (eid == 0x27 && len >= 54) { W.roc_granted = 1; if (p[46]) wlog("channel grant status %d\n", p[46]); }
        return;
    }
    if (eid != 6 && (ext == 0x87 || eid == 0x13 || eid == 0x23 || eid == 0x96 || eid == 0x0d || eid == 0x0f || eid == 0x27 || eid == 0xf0 || eid == 0x07 || !seq)) {
        if (eid == 0x0d) { W.scan_done = 1; }
        else if (eid == 0x13) { if (W.state == 3 && !W.bl_at) { W.bl_at = ticks_ms(); W.bl_probed = 0; wlog("firmware: beacons lost (reason %d), asking the access point\n", len > 37 ? p[37] : -1); } else if (W.state == 2) { W.lost = 1; strcpy(W.lost_why, "lost the beacons of the network"); } }
        else if (eid == 0x27 && len >= 48 && p[38] == 3 && dbg_lines < 300) {       /* firmware's own log */
            int n = *(u16 *)(p + 44), i; char s[200]; if (n > 190) n = 190; if (46 + n > len) n = len - 46;
            for (i = 0; i < n; i++) s[i] = p[46 + i] >= 32 && p[46 + i] < 127 ? p[46 + i] : ' ';
            while (n && s[n - 1] == ' ') n--; s[n] = 0; if (n) { wlog("fw: %s\n", s); dbg_lines++; }
        } else if (eid == 0xf0) wlog("firmware reported a crash (coredump event)\n");
        return;
    }
    if (want_seq && want_any >> seq & 1) { resp_len = len < (int)sizeof resp ? len : (int)sizeof resp; memcpy(resp, p, resp_len); got_resp = 1; }
}
static int card_tid, card_seq;                                   /* of a frame the card turned into an Ethernet frame */
static void frame_rx(const u8 *p, int len) {
    u32 d0 = *(u32 *)p, d1 = *(u32 *)(p + 4), d2 = *(u32 *)(p + 8), d3 = *(u32 *)(p + 12);
    int off = 24, rssi = -100, rate = 0, chan = (d3 >> 8) & 0xff, sec = (d1 >> 16) & 31, ht = d2 >> 13 & 1, gap;
    if ((int)(d0 & 0xffff) < len) len = d0 & 0xffff;
    if (d1 & ((1u << 27) | (1u << 25) | (1u << 28))) return;        /* FCS error, ICV/MIC error, band 1 */
    if (d2 & ((1u << 23) | (1u << 24))) return;
    if (ht) card_tid = -1; if (d1 & (1u << 14)) { u32 v = *(u32 *)(p + off + 8); if (ht) card_seq = v >> 4 & 0xfff, card_tid = v >> 16 & 15; off += 16; }                                 /* group 4 */
    if (d1 & (1u << 11)) off += 16;                                 /* group 1 */
    if (d1 & (1u << 12)) off += 8;                                  /* group 2 */
    if (d1 & (1u << 13)) {                                          /* group 3: signal */
        u32 v1 = *(u32 *)(p + off + 4); rate = *(u32 *)(p + off); off += 8;
        if (d1 & (1u << 15)) { v1 = *(u32 *)(p + off + 24); off += 72; }
        { int a = ((int)(v1 & 0xff) - 220) / 2, b = ((int)(v1 >> 8 & 0xff) - 220) / 2; rssi = a > b && a < 0 ? a : b < 0 ? b : a; }
    }
    gap = off + 2 * ((d2 >> 14) & 3);
    if (gap >= len) return;
    if (ht) { data_rx(p + gap, len - gap, 1, sec && !(d1 & (3u << 23)), *(u32 *)(p + 16) & 3); return; }
    {
        const u8 *f = p + gap; int fl = len - gap, type = f[0] >> 2 & 3;
        if (fl < 24) return;
        if (type == 0) { int st = f[0] >> 4 & 15; if (st == 8 || st == 5) scan_add(f, fl, chan, rssi); mgmt_rx(f, fl, chan, rssi); }
        else if (type == 2) { if (!memcmp(f + 10, W.bssid, 6)) { W.rssi = rssi; W.last_rx = ticks_ms(); if (rate && !(f[4] & 1)) W.rate = rate; } data_rx(f, fl, 0, sec && !(d1 & (3u << 23)), *(u32 *)(p + 16) & 3); }
    }
}
static void rx_handle(const u8 *p, int len) {
    u32 d0; int type, flag;
    if (len < 8) return;
    d0 = *(u32 *)p; type = d0 >> 27; flag = (d0 >> 16) & 15;
    if (type == 7 && flag == 1) type = 8;
    if (type == 6) tx_free(p, len);
    else if (type == 7) mcu_event(p, len);
    else if (type == 2 || type == 8) frame_rx(p, len);
}
static int rx_ring(Ring *r) {
    int k = 0;
    while (k < 64) {
        int t = r->tail; u32 c = r->d[t * 4 + 1], len;
        if (!(c & DMA_DONE)) break;
        len = (c >> 16) & 0x3fff; if (len > (u32)r->bsz) len = r->bsz;
        rx_handle(r->buf[t], len);
        r->d[r->head * 4] = dmaa(r->buf[t]); r->d[r->head * 4 + 2] = 0; r->d[r->head * 4 + 3] = 0; r->d[r->head * 4 + 1] = (u32)r->bsz << 16;
        { u8 *b = r->buf[r->head]; r->buf[r->head] = r->buf[t]; r->buf[t] = b; }   /* the buffer moves to the free slot */
        r->head = (r->head + 1) % r->n; r->tail = (t + 1) % r->n; k++;
    }
    if (k) { __asm__ volatile("mfence" ::: "memory"); raw_wr(r->regs + 8, r->head); }
    return k;
}
#ifndef WIFI_TEST
/* No interrupt comes here, but the card still waits for an answer to each of its signs, as Linux gives it in mt792x_irq_tasklet: what is written back is taken away. Without that an MT7902 kept its answers until the next command came, or took none
 * at all any more */
static void signs(void) { static u64 at; u32 v; if (!is7902() || (!in_mcu && ticks_ms() - at < 5)) return; at = ticks_ms(); if ((v = raw_rd(WFDMA0_HOST_INT_STA)) && v != 0xffffffff) raw_wr(WFDMA0_HOST_INT_STA, v); if ((v = raw_rd(MCU_CMD)) && v != 0xffffffff) { raw_wr(MCU_CMD, v); if (!wakes++) wlog("the card's first sign: %08x\n", v); if (v & 14 && !halted && W.state < 3) { halted = 1; wlog("its program reports an error and stops (%x), %d ms after its start: the card is started again at once\n", v, (int)(ticks_ms() - ran)); } } }
static void rx_poll(void) { if (!W.up && !t17.n) return; signs(); rx_ring(&r0); if (r4.n) rx_ring(&r4); rx_ring(&r2); tx_clean(&t0); tx_clean(&t17); tx_clean(&t16); }

/* ================================================================ transmit an 802.11 frame */
static int tx80211(const u8 *f, int len, int wcid, int fixed, int protect) {
    u8 *b = tx_slot(&t0); u32 *w; int fc_type = f[0] >> 2 & 3, fc_st = f[0] >> 4 & 15, hl = 24, q = fc_type == 0 ? 0x10 : 1;
    if (!b || len > t0.bsz - 64) return 0;
    if (t0.n <= NTX) { int h = t0.head; u64 end = ticks_ms() + 4; while (tx_out[h] && W.frees && ticks_ms() - tx_when[h] < 1000) { if (ticks_ms() >= end) return 0; rx_poll(); drowse(20); } tx_out[h] = 1; tx_when[h] = ticks_ms(); b = t0.buf[h]; }      /* the card reads the frame when it is sent, not before, and maybe more than once */
    if (fc_type == 2 && (fc_st & 8)) hl = 26;
    memset(b, 0, 64); memcpy(b + 64, f, len); w = (u32 *)b;
    w[0] = (u32)(len + 32) | (0u << 23) | ((u32)q << 25);
    w[1] = (1u << 31) | (wcid & 0x3ff) | (2u << 16) | ((u32)(hl / 2) << 11);
    w[2] = ((u32)fc_type << 4) | fc_st | ((f[4] & 1) ? 1u << 10 : 0);
    w[3] = 15u << 11 | (protect ? 1u << 1 : 0);
    w[7] = ((u32)fc_type << 20) | ((u32)fc_st << 16);
    if (fixed) {
        static const u8 hw[12] = { 0, 1, 2, 3, 11, 15, 10, 14, 9, 13, 8, 12 };     /* mt76_rates: 1 2 5.5 11 6 9 12 18 24 36 48 54 */
        int i = 0, rate; while (i < 12 && !(W.basic >> i & 1)) i++; if (i == 12) i = 0;
        if (W.band) i += 4; if (i > 11) i = 4;
        rate = (i >= 4 ? 1 << 6 : 0) | hw[i];                     /* the network's lowest basic rate */
        w[2] |= (1u << 31) | (1u << 13); w[3] |= 1u << 28;
        w[6] = (1u << 2) | ((u32)rate << 16);
        w[7] |= 24u << 11;
    }
    *(u16 *)(b + 32) = (u16)(t0.head | 0x8000);                     /* token */
    *(u32 *)(b + 40) = dmaa(b + 64); *(u16 *)(b + 44) = (u16)(len | 0x8000);
    return tx_kick(&t0, 64);
}
#endif

/* ================================================================ firmware download */
static u32 be32(const u8 *p) { return (u32)p[0] << 24 | (u32)p[1] << 16 | (u32)p[2] << 8 | p[3]; }
static int init_download(u32 addr, u32 len, u32 mode) {
    u32 r[3] = { addr, len, mode };
    return mcu_send(K_MCU, (addr == 0x200000 || addr == 0x900000) ? 0x05 : 0x01, 0, 0, r, 12, 1);
}
static int send_scatter(const u8 *p, u32 len) {
    while (len) { int n = len > 4096 ? 4096 : len; if (mcu_send(K_MCU, 0xee, 0, 0, p, n, 0)) return 0; p += n; len -= n; }
    return 1;
}
static int load_patch(void) {
    const char *file = is7902() ? "/system/firmware/WIFI_MT7902_patch_mcu_1_1_hdr.bin" : "/system/firmware/WIFI_MT7961_patch_mcu_1_2_hdr.bin"; size_t n; u8 *f = (u8 *)read_file(file, &n); u32 req, nreg, i; int s, ok = 0;
    if (!f) { snprintf(W.why, sizeof W.why, "firmware file missing: %s", file); return 0; }
    req = 1; s = mcu_send(K_MCU, 0x10, 0, 0, &req, 4, 1);
    if (!s && is7902()) { req = 0; mcu_send(K_MCU, 0x10, 0, 0, &req, 4, 1); req = 1; s = mcu_send(K_MCU, 0x10, 0, 0, &req, 4, 1); }      /* and it did, but the answer came late: it is ours already */
    wlog("patch semaphore: %d (1 = already loaded, 2 = go ahead)\n", s);
    if (s == 1) { free(f); return 1; }
    if (s != 2) { snprintf(W.why, sizeof W.why, "card refused the firmware patch (semaphore %d)", s); free(f); return 0; }
    nreg = be32(f + 44);
    wlog("patch %.16s, %u sections\n", (char *)f, nreg);
    for (i = 0; i < nreg && 96 + (i + 1) * 64 <= n; i++) {
        const u8 *sec = f + 96 + i * 64; u32 addr = be32(sec + 12), len = be32(sec + 16), info = be32(sec + 20), offs = be32(sec + 4), mode = 1u << 31;
        if ((be32(sec) & 0xffff) != 2 || offs + len > n) { wlog("patch section %u bad\n", i); goto out; }
        if (info != 0xffffffff) { int enc = info >> 24; if (enc == 1) mode |= 1 | ((info & 0xff) << 1 & 6) | 8; else if (enc == 2) mode |= 1 | 64 | 8; }
        wlog("patch section %u: %u bytes to %08x mode %08x\n", i, len, addr, mode);
        if (init_download(addr, len, mode) < 0 || !send_scatter(f + offs, len)) goto out;
    }
    { u32 z = 0; s = mcu_send(K_MCU, 0x07, 0, 0, &z, 4, 1); wlog("patch finish: %d\n", s); }
    ok = 1;
out:
    req = 0; s = mcu_send(K_MCU, 0x10, 0, 0, &req, 4, 1);
    if (s != 3) { wlog("patch semaphore release: %d\n", s); ok = 0; }
    if (!ok) strcpy(W.why, "firmware patch download failed");
    free(f); return ok;
}
static int load_ram(void) {
    const char *file = is7902() ? "/system/firmware/WIFI_RAM_CODE_MT7902_1.bin" : "/system/firmware/WIFI_RAM_CODE_MT7961_1.bin"; size_t n; u8 *f = (u8 *)read_file(file, &n); const u8 *hdr; int nreg, i; u32 off = 0, override = 0;
    if (!f) { snprintf(W.why, sizeof W.why, "firmware file missing: %s", file); return 0; }
    hdr = f + n - 36; nreg = hdr[2];
    memcpy(W.fwver, hdr + 7, 10); W.fwver[10] = '-'; memcpy(W.fwver + 11, hdr + 17, 15); W.fwver[26] = 0;
    wlog("firmware %s, %d regions\n", W.fwver, nreg);
    for (i = 0; i < nreg; i++) {
        const u8 *rg = hdr - (nreg - i) * 40; u32 addr = *(u32 *)(rg + 16), len = *(u32 *)(rg + 20); int fs = rg[24];
        u32 mode = (1u << 31) | ((fs & 1) ? 1 | 8 : 0) | ((fs & 16) ? 64 : 0) | (fs & 6);
        if (!(fs & 64)) {
            if (fs & 32) override = addr;
            wlog("region %d: %u bytes to %08x mode %08x\n", i, len, addr, mode);
            if (off + len > n || init_download(addr, len, mode) < 0 || !send_scatter(f + off, len)) { strcpy(W.why, "firmware download failed"); free(f); return 0; }
        }
        off += len;
    }
    { u32 r[2] = { override ? 1u : 0u, override }; if (mcu_send(K_MCU, 0x02, 0, 0, r, 8, 1) < 0) { strcpy(W.why, "firmware did not start"); free(f); return 0; } }
    free(f);
    if (!poll(CONN_ON_MISC, 3, 3, 1500)) { strcpy(W.why, "firmware started but did not report ready"); wlog("CONN_ON_MISC %08x\n", rd(CONN_ON_MISC)); return 0; }
    return 1;
}

/* ================================================================ bring-up */
static void dma_prefetch(void) {
    static const u32 rx[][2] = { {0x680, 0x0}, {0x688, 0x40}, {0x68c, 0x80}, {0x690, 0xc0}, {0x694, 0x100} };
    static const u32 tx[][2] = { {0x600, 0x140}, {0x604, 0x180}, {0x608, 0x1c0}, {0x60c, 0x200}, {0x610, 0x240}, {0x614, 0x280}, {0x618, 0x2c0}, {0x640, 0x340}, {0x644, 0x380} };
    static const u32 rx02[] = { 0x680, 0x684, 0x688, 0x68c }, tx02[] = { 0x600, 0x604, 0x608, 0x60c, 0x610, 0x614, 0x618, 0x63c, 0x640 };
    int i;
    if (is7902()) { for (i = 0; i < 4; i++) wr(WFDMA0(rx02[i]), (u32)i * 0x40 << 16 | 4); for (i = 0; i < 9; i++) wr(WFDMA0(tx02[i]), (u32)(0x100 + i * 0x40) << 16 | 4); return; }
    for (i = 0; i < 5; i++) wr(WFDMA0(rx[i][0]), rx[i][1] << 16 | 4);
    for (i = 0; i < 9; i++) wr(WFDMA0(tx[i][0]), tx[i][1] << 16 | 4);
}
static int dma_setup(void) {
    int big = dma_size >= 800 * 4096; memset(tx_out, 0, sizeof tx_out);
    clrb(WFDMA0_GLO_CFG, GLO_TX_DMA_EN | GLO_RX_DMA_EN | (1u << 15) | (1u << 28) | (1u << 27) | (1u << 21));
    if (!poll(WFDMA0_GLO_CFG, GLO_TX_BUSY | GLO_RX_BUSY, 0, 100)) { strcpy(W.why, "DMA engine stays busy"); return 0; }
    clrb(WFDMA0_GLO_CFG_EXT0, 1u << 6); setb(DMASHDL_SW_CONTROL, 1u << 28);
    clrb(WFDMA0_RST, (1u << 4) | (1u << 5)); setb(WFDMA0_RST, (1u << 4) | (1u << 5));
    if (!ring_init(&t0, TX_RING_BASE + 0 * 16, big ? NTX : 64, 2304, 0) || !ring_init(&t16, TX_RING_BASE + 16 * 16, 32, 4096, 0) ||
        !ring_init(&t17, TX_RING_BASE + (is7902() ? 15 : 17) * 16, 32, 2048, 0)) { strcpy(W.why, "out of DMA memory"); return 0; }
    wr(WFDMA0(0x600), 4);                                           /* TX ring 0 ext ctrl */
    memset(&r4, 0, sizeof r4); if (!ring_init(&r0, RX_RING_BASE + 0 * 16, is7902() ? 64 : 8, 2048, 1) || (!is7902() && !ring_init(&r4, RX_RING_BASE + 4 * 16, big ? 128 : 32, 2048, 1)) ||
        !ring_init(&r2, RX_RING_BASE + 2 * 16, big ? 1024 : dma_size >= 480 * 4096 ? 512 : 128, 2048, 1)) { strcpy(W.why, "out of DMA memory"); return 0; }
    dma_prefetch();
    wr(WFDMA0_RST_DTX_PTR, ~0u);
    wr(WFDMA0_PRI_DLY_INT, 0);
    setb(WFDMA0_GLO_CFG, (1u << 6) | (1u << 12) | (1u << 30) | (1u << 28) | (3u << 4) | (1u << 11) | (1u << 13) | (1u << 15) | (1u << 21));
    setb(WFDMA0_GLO_CFG, GLO_TX_DMA_EN | GLO_RX_DMA_EN);
    setb(WFDMA_DUMMY_CR, 1u << 1);
    if (is7902()) { u32 v = raw_rd(MCU_CMD); raw_wr(MCU_CMD, v); halted = 0; }      /* nothing of the last try counts */
    setb(MCU2HOST_SW_INT_ENA, 1u << 0);
    return 1;
}
static int find_card(void) {
    EFI_GUID g = G_PCIIO; EFI_HANDLE *h; u64 n = 0, i; u32 id = 0;
    pci = 0;
    if (EFI_ERR(BS->LocateHandleBuffer(2, &g, 0, &n, &h))) return 0;
    for (i = 0; i < n; i++) {
        PCIIO *p = proto(h[i], g);
        if (!p || EFI_ERR(p->PciRead(p, 2, 0, 1, &id))) continue;
        if ((id & 0xffff) == 0x14c3 && ((id >> 16) == 0x7961 || (id >> 16) == 0x0608 || (id >> 16) == 0x7902)) { pci = p; pci_dev_id = id >> 16; p->GetLocation(p, &n, &pci_bus, &pci_slot, &pci_fn); break; }
    }
    BS->FreePool(h);
    return pci != 0;
}
static int own_driver(void) {                                    /* take the chip from its power-saving firmware */
    int i;
    for (i = 0; i < 10; i++) { wr(CONN_ON_LPCTL, 1); if (poll(CONN_ON_LPCTL, 4, 4, 50)) break; }
    for (i = 0; i < 10; i++) { wr(CONN_ON_LPCTL, 2); if (poll(CONN_ON_LPCTL, 4, 0, 50)) return 1; }
    return 0;
}
static int nic_capability(void) {
    int i, n; u8 *p;
    if (mcu_send(K_CE, 0x8a, 0, 0, 0, 0, 1) < 0 || resp_len < 40) return 0;
    p = resp + 36; n = *(u16 *)p; p += 4;
    for (i = 0; i < n && p + 8 <= resp + resp_len; i++) {
        u32 type = *(u32 *)p, len = *(u32 *)(p + 4); p += 8;
        if (p + len > resp + resp_len) break;
        if (type == 7 && len >= 6) memcpy(W.mac, p, 6);
        p += len;
    }
    return W.mac[0] || W.mac[1] || W.mac[2] || W.mac[3] || W.mac[4] || W.mac[5];
}

/* channels we may use (country rules); flags: 2 no initiating (passive), 8 radar */
static const u8 ch24[] = { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13 };
static const u8 ch5[] = { 36, 40, 44, 48, 52, 56, 60, 64, 100, 104, 108, 112, 116, 120, 124, 128, 132, 136, 140, 149, 153, 157, 161, 165 };
static char country[3] = "NO";
static int ch_flags(int c) { return c >= 52 && c <= 144 ? 0xa : 0; }            /* radar channels: listen only until the network is heard */
static int ch_power(int c) { return c <= 14 ? 40 : c >= 149 ? 28 : 46; }          /* half dBm: 20, 14 (25 mW), 23 */
static void set_domain(void) {
    u8 m[12 + 48 * 8]; int i, k = 12;
    memset(m, 0, sizeof m); m[0] = country[0]; m[1] = country[1]; m[4] = 0; m[5] = 3; m[6] = 3;
    for (i = 0; i < (int)sizeof ch24; i++, k += 8) { m[k] = ch24[i]; *(u32 *)(m + k + 4) = 0; }
    for (i = 0; i < (int)sizeof ch5; i++, k += 8) { m[k] = ch5[i]; *(u32 *)(m + k + 4) = ch_flags(ch5[i]); }
    m[8] = sizeof ch24; m[9] = sizeof ch5;
    mcu_send(K_CE, 0x0f, 0, 0, m, k, 0);
}
static void set_power(void) {                                    /* rate power limits: 20 dBm (2.4 GHz), 23 dBm (5 GHz) */
    static u8 m[44 + 8 * 162]; int band, i, j;
    for (band = 1; band <= 2; band++) {
        const u8 *list = band == 1 ? ch24 : ch5; int n = band == 1 ? (int)sizeof ch24 : (int)sizeof ch5;
        for (i = 0; i < n; i += 8) {
            int k = n - i < 8 ? n - i : 8; u32 rr[2] = { 0x820c8000, 0 };
            memset(m, 0, sizeof m); m[4] = k; m[5] = band; m[6] = band == 2 && i + k >= n; m[8] = country[0]; m[9] = country[1];
            for (j = 0; j < k; j++) { m[44 + j * 162] = list[i + j]; memset(m + 44 + j * 162 + 1, ch_power(list[i + j]), 161); }
            mcu_send(K_CE, 0x5d, 0, 0, m, 44 + k * 162, 0);
            mcu_send(K_CE, 0xc0, 0, 1, rr, 8, 1);                   /* read a register: keeps the firmware's buffers in step */
        }
    }
}
static void set_chan_info(int ext, int chan, int band) {
    u8 m[76]; memset(m, 0, sizeof m);
    m[0] = chan; m[1] = chan; m[2] = 0; m[3] = 2; m[4] = ext == 0x4e ? 3 : 2; m[5] = 0; m[6] = 0; m[10] = band;
    mcu_send(K_EXT, 0xed, ext, 0, m, sizeof m, 1);
}
static void set_edca(void) {
    static const int cwmin[4] = { 3, 7, 15, 15 }, cwmax[4] = { 7, 15, 1023, 1023 }, aifs[4] = { 2, 2, 3, 7 }, txop[4] = { 47, 94, 0, 0 }, aci[4] = { 1, 0, 2, 3 };
    u8 m[44]; int ac; memset(m, 0, sizeof m);
    for (ac = 0; ac < 4; ac++) { u8 *e = m + aci[ac] * 10; *(u16 *)e = cwmin[ac]; *(u16 *)(e + 2) = cwmax[ac]; *(u16 *)(e + 4) = txop[ac]; *(u16 *)(e + 6) = aifs[ac]; }
    m[40] = 0; m[41] = W.wmm; m[42] = 0;
    mcu_send(K_CE, 0x1d, 0, 0, m, sizeof m, 0);
}
/* BSS_INFO "basic" block; conn_state 1 = not connected */
static void bss_basic(u8 *t, int active, int conn_state, const u8 *bssid) {          /* bssid 0: the first, empty version */
    memset(t, 0, 32);
    *(u16 *)t = 0; *(u16 *)(t + 2) = 32; t[4] = active; t[5] = 0; t[6] = 0; t[7] = 0;
    *(u32 *)(t + 8) = 0x10001; t[12] = conn_state; t[13] = 0; if (bssid) memcpy(t + 14, bssid, 6);
    *(u16 *)(t + 20) = WCID_OWN; *(u16 *)(t + 26) = WCID_OWN;
    if (bssid) { *(u16 *)(t + 22) = W.bint; t[24] = W.dtim; t[25] = mode_bits(); *(u16 *)(t + 28) = phy_bits(); }
}
static int add_dev(void) {
    u8 dev[16], b[36];
    memset(dev, 0, sizeof dev); *(u16 *)(dev + 4) = 0; *(u16 *)(dev + 6) = 12; dev[8] = 1; memcpy(dev + 10, W.mac, 6);
    if (mcu_send(K_UNI, 0x01, 0, 0, dev, 16, 1)) return 0;
    memset(b, 0, 4); bss_basic(b + 4, 1, 1, 0);
    return mcu_send(K_UNI, 0x02, 0, 0, b, 36, 1) == 0;
}
static void halt_dma(void) { if (!pci || !t17.n) return; clrb(WFDMA0_GLO_CFG, GLO_TX_DMA_EN | GLO_RX_DMA_EN); poll(WFDMA0_GLO_CFG, GLO_TX_BUSY | GLO_RX_BUSY, 0, 100); }
/* As Linux leaves it (mt792x_dma_cleanup, mt792x_wfsys_reset): its DMA and its processor begin anew. "reboot" does not take the power from the card, and an
 * MT7902 whose program still ran does not answer the first command of the next start (seen on a Gigabyte B650E EAGLE WIFI6E; Linux knows it too, as "Failed to get
 * patch semaphore"). Those resets do not help it, and switching its power off and on helped once and once not. So its whole slot is reset, before a restart and at every start */
int pci_first_state(int bdf, int how, void (*wait)(int ms)); static int bdf_(void) { return (int)(pci_bus << 8 | pci_slot << 3 | pci_fn); }
static int core_reset(void) { clrb(WFSYS_SW_RST_B, 1); doze(50); setb(WFSYS_SW_RST_B, 1); return poll(WFSYS_SW_RST_B, 16, 16, 500); }
void wifi_halt(void) {
    if (!pci || !dma_host || !t17.n) return; W.up = 0; if (raw_rd(0) == 0xffffffff && raw_rd(0x10000) == 0xffffffff) return;
    own_driver(); halt_dma(); wr(WFDMA0_HOST_INT_ENA, 0); wr(PCIE_MAC_INT_ENABLE, 0); clrb(WFDMA0_RST, 3u << 4); setb(WFDMA0_RST, 3u << 4); core_reset(); if (is7902()) pci_first_state(bdf_(), 2, doze);
}
/* the last way out: the card's own power state, off and on again (PCI Power Management 1.2, chapter 3.2.4), and then the settings that it may have forgotten */
static int power_cycle(void) {
    u32 c[16]; u8 at, id; int i, k = 0; u16 p; if (EFI_ERR(pci->PciRead(pci, 2, 0, 16, c)) || !(c[1] >> 16 & 16)) return 0;
    for (at = c[13] & 0xfc; at && k++ < 48; at = p >> 8 & 0xfc) { if (EFI_ERR(pci->PciRead(pci, 1, at, 1, &p))) return 0; if ((id = (u8)p) == 1) break; } if (!at || k > 48) return 0;
    if (EFI_ERR(pci->PciRead(pci, 1, at + 4, 1, &p))) return 0; p = (p & 0x7ffc) | 3; pci->PciWrite(pci, 1, at + 4, 1, &p); doze(50); p &= ~3; pci->PciWrite(pci, 1, at + 4, 1, &p); doze(50);
    for (i = 15; i > 0; i--) if (i != 2) pci->PciWrite(pci, 2, i * 4, 1, &c[i]); doze(10); return 1;
}

void bt_rest(int on); static int gentle; extern int bt_chip; enum { TURNS = 8 };
/* An MT7902 takes the first command and often does not answer it: at about every second start of a PC, sometimes eleven times in a row, whether its Bluetooth runs or not. Why is not known. So it is started in several ways, one after the
 * other, each within a second, and the log says which one it was that helped (the line "started by way"). how: pci_first_state(), 0 power off and on, 3 nothing of these */
enum { W_ALL = 1, W_EMI = 2, W_WAIT = 4 }; static const struct { u8 how, more; } ways[TURNS] = { { 2, 0 }, { 3, W_ALL }, { 2, W_EMI }, { 3, W_EMI }, { 0, W_EMI }, { 2, W_ALL | W_WAIT }, { 3, W_ALL | W_EMI }, { 2, W_WAIT } }; static int way;
static int bring_up(void) {
    EFI_STATUS s; u64 attr = 0;
    memset(&W, 0, sizeof W); wln = 0; dbg_lines = 0; halted = 0; wakes = 0;
    wlog("sildenOS %s Wi-Fi driver\n", OS_VERSION);
    if (!find_card()) { strcpy(W.why, "no MediaTek MT7921 or MT7902 Wi-Fi card found"); wlog("%s\n", W.why); return 0; }
    wlog("card %s, 14c3:%04x at PCI %02x:%02x.%x\n", card_name(), pci_dev_id, (int)pci_bus, (int)pci_slot, (int)pci_fn); /* Bluetooth is left alone: that it runs is not the reason (see ways) */
    pci->Attributes(pci, 4, 0, &attr);
    s = pci->Attributes(pci, 2, attr & 0x600, 0);
    wlog("PCI attributes supported %x, enable memory+bus master: %s\n", (unsigned)attr, EFI_ERR(s) ? "failed" : "ok");
    if (!dma_host) {
        void *host = 0; u64 pages = 800, bytes, dev = 0;
        if (EFI_ERR(pci->AllocateBuffer(pci, 0, 4, pages, &host, 0)) || !host) pages = 480, host = 0;
        if (!host && (EFI_ERR(pci->AllocateBuffer(pci, 0, 4, pages, &host, 0)) || !host)) pages = 256, host = 0;
        bytes = pages * 4096; if (!host && (EFI_ERR(pci->AllocateBuffer(pci, 0, 4, pages, &host, 0)) || !host)) { strcpy(W.why, "no memory for DMA"); wlog("%s\n", W.why); return 0; }
        if (EFI_ERR(pci->Map(pci, 2, host, &bytes, &dev, &dma_map)) || bytes < pages * 4096) { strcpy(W.why, "could not map DMA memory"); wlog("%s (%u bytes)\n", W.why, (unsigned)bytes); return 0; }
        dma_host = host; dma_dev = dev; dma_size = bytes;
        wlog("DMA memory %p, card sees it at %x:%08x\n", host, (unsigned)(dev >> 32), (unsigned)dev);
        if (dev + bytes > 0x100000000ull) { strcpy(W.why, "DMA memory above 4 GB"); wlog("%s\n", W.why); return 0; }
    }
    int turn = 0; if (is7902()) wlog("found: ready %08x, owner %08x, reset %08x, DMA %08x\n", rd(CONN_ON_MISC), rd(CONN_ON_LPCTL), rd(WFSYS_SW_RST_B), rd(WFDMA0_GLO_CFG));
    again: if (is7902()) {
        static const char *const what[] = { "its power off and on", "a reset of its own", "a reset of its slot", "as it is" }; int how = ways[turn].how, ok = how == 3 ? 1 : how ? pci_first_state(bdf_(), how, doze) : power_cycle(); way = ways[turn].more;
        wlog("try %d, %s%s%s%s: %s\n", turn + 1, what[how], way & W_ALL ? ", all of Wi-Fi anew" : "", way & W_EMI ? ", memory protected" : "", way & W_WAIT ? ", with time" : "", ok > 0 ? "done" : ok ? "it did not come back" : "not possible"); doze(way & W_WAIT ? 600 : 100); }
    dma_used = 0; if (turn && turn < TURNS) W.why[0] = 0;
    if (raw_rd(0) == 0xffffffff && raw_rd(0x10000) == 0xffffffff) { strcpy(W.why, "the card does not answer (registers read all ones)"); wlog("%s\n", W.why); goto next; }
    if (!own_driver()) { strcpy(W.why, "could not wake the card (driver own)"); wlog("%s, LPCTL %08x\n", W.why, rd(CONN_ON_LPCTL)); goto next; }
    W.chip = rd(HW_CHIPID) & 0xffff; W.rev = rd(HW_REV) & 0xff;
    wlog("chip %04x revision %02x\n", W.chip, W.rev);
    if (is7902() && way & W_EMI) setb(HW_EMI_CTL, 2); if (is7902() && way & W_ALL) { setb(RGU_WF_SUBSYS_RST, 1); doze(20); clrb(RGU_WF_SUBSYS_RST, 1); doze(50); own_driver(); }
    if (!core_reset()) { strcpy(W.why, "Wi-Fi core did not come out of reset"); wlog("%s\n", W.why); goto next; }
    wr(WFDMA0_HOST_INT_ENA, 0); wr(PCIE_MAC_INT_ENABLE, 0);
    if (!dma_setup()) { wlog("%s\n", W.why); goto next; }
    wlog("DMA rings ready, %u KB used\n", (unsigned)(dma_used / 1024));
    wr(SWDEF_MODE, 0);
    wr(TOP_LPCR_HOST_BAND0, 2);                                      /* driver own */
    if (!poll(TOP_LPCR_HOST_BAND0, 1, 0, 500)) { strcpy(W.why, "card did not give the driver control"); wlog("%s\n", W.why); goto next; }
    setb(PCIE_MAC_PM, 1u << 8);
    if (!load_patch() || !load_ram()) {
        wlog("%s\n", W.why); wlog("commands: ours %u, the card's %u; events: ours %u, the card's %u; DMA %08x, ready %08x, owner %08x, reset %08x; Bluetooth %s\n", raw_rd(t17.regs + 8), raw_rd(t17.regs + 12), raw_rd(r0.regs + 8), raw_rd(r0.regs + 12), rd(WFDMA0_GLO_CFG), rd(CONN_ON_MISC), rd(CONN_ON_LPCTL), rd(WFSYS_SW_RST_B), bt_chip ? "runs" : "is off");
        next: if (++turn >= (is7902() ? TURNS : 2)) return 0; if (t17.n) halt_dma(); if (!is7902()) wlog("once more\n"), doze(200); goto again;
    }
    ran = ticks_ms(); wlog("firmware running\n"); if (is7902()) wlog("started by way %d, EMI %08x, signs %u\n", turn + 1, rd(HW_EMI_CTL), wakes);
    W.up = 1;
    if (!nic_capability()) { strcpy(W.why, "firmware did not report a MAC address"); wlog("%s\n", W.why); return 0; }
    wlog("MAC %02x:%02x:%02x:%02x:%02x:%02x\n", W.mac[0], W.mac[1], W.mac[2], W.mac[3], W.mac[4], W.mac[5]);
    { u8 c[4] = { 1, 0, 0, 0 }; mcu_send(K_CE, 0xc5, 0, 0, c, 4, 0); }                               /* firmware log to us */
    { u8 e[4] = { 0, 1, 0, 0 }; mcu_send(K_EXT, 0xed, 0x21, 0, e, 4, 1); }                            /* calibration from efuse */
    rmw(MDP_DCR1, 0xffff << 3 & 0xfff8, 1536 << 3); setb(MDP_DCR0, (1u << 15) | (1u << 19));
    { int i; for (i = 0; i < 20; i++) { rmw(WTBL_UPDATE, 0x3ff, i | (1u << 12)); poll(WTBL_UPDATE, 1u << 31, 0, 50); } }
    { u8 r[12] = { 1, 0, 0, 0 }; *(u32 *)(r + 4) = 0x92b; *(u32 *)(r + 8) = 2; mcu_send(K_EXT, 0xed, 0x3e, 0, r, 12, 1); }
    { u8 m[4] = { 1, 0, 0, 0 }; mcu_send(K_EXT, 0xed, 0x46, 0, m, 4, 1); }                           /* MAC on */
    set_domain();
    set_chan_info(0x4e, 1, 0);
    set_power();
    if (!add_dev()) { strcpy(W.why, "firmware refused the station interface"); wlog("%s\n", W.why); return 0; }
    set_edca();
    { u8 f[68]; memset(f, 0, sizeof f); f[4] = 1; *(u32 *)(f + 8) = 1u << 31; mcu_send(K_CE, 0x0a, 0, 0, f, sizeof f, 0); }
    wlog("ready\n");
    return 1;
}

/* ================================================================ scanning */
static u64 le_ts;
static void parse_rsn(Bss *b, const u8 *ie, int len) {
    const u8 *p = ie + 2, *e = ie + 2 + len; int n, i;
    b->rsn = 1; if (len > (int)sizeof b->rsn_ie - 2) len = sizeof b->rsn_ie - 2;
    memcpy(b->rsn_ie, ie, len + 2); b->rsn_len = len + 2;
    if (p + 6 > e) return;
    b->group = p[5]; p += 6;
    if (p + 2 > e) return; n = p[0] | p[1] << 8; p += 2;
    for (i = 0; i < n && p + 4 <= e; i++, p += 4) if (p[3] == 4) b->pairwise_ccmp = 1;
    if (p + 2 > e) return; n = p[0] | p[1] << 8; p += 2;
    for (i = 0; i < n && p + 4 <= e; i++, p += 4) { if (p[3] == 2) b->psk = 1; if (p[3] == 6) b->psk256 = 1; if (p[3] == 8) b->sae = 1; }
    if (p + 2 <= e) b->mfpr = p[0] >> 6 & 1;
}
static void scan_add(const u8 *f, int len, int chan, int rssi) {
    const u8 *ie = f + 36, *end = f + len; Bss *b = 0; int i;
    if (len < 36) return;
    for (i = 0; i < nbss; i++) if (!memcmp(bss[i].bssid, f + 16, 6)) { b = &bss[i]; break; }
    if (!b) {
        if (nbss < 64) b = &bss[nbss++];
        else { if (!W.scanning) return; for (b = bss, i = 1; i < nbss; i++) if (bss[i].rssi < b->rssi) b = &bss[i]; if (b->rssi >= rssi) return; }   /* full: the weakest goes */
        memset(b, 0, sizeof *b); memcpy(b->bssid, f + 16, 6);
    }
    b->rssi = rssi; b->chan = chan; b->seen = ticks_ms();
    b->bint = f[32] | f[33] << 8; b->privacy = f[34] >> 4 & 1;
    b->nrates = 0; b->rsn = b->psk = b->psk256 = b->sae = b->mfpr = b->pairwise_ccmp = b->ht = b->wmm = b->vht = b->he = b->second = b->vht_width = 0;
    while (ie + 2 <= end && ie + 2 + ie[1] <= end) {
        int id = ie[0], l = ie[1];
        if (id == 0 && l <= 32) {                                      /* a hidden network sends an empty name, or zeros: that must not wipe a name learnt from its answer */
            for (i = 0; i < l && !ie[2 + i]; i++);
            if (i < l) { memcpy(b->ssid, ie + 2, l); b->ssid[l] = 0; b->ssid_len = l; }
        }
        else if ((id == 1 || id == 50)) { for (i = 0; i < l && b->nrates < 16; i++) b->rates[b->nrates++] = ie[2 + i]; }
        else if (id == 3 && l >= 1) b->chan = ie[2];
        else if (id == 5 && l >= 2) b->dtim = ie[3];
        else if (id == 61 && l >= 1) b->chan = ie[2];
        else if (id == 48) parse_rsn(b, ie, l);
        else if (id == 221 && l >= 4 && ie[2] == 0 && ie[3] == 0x50 && ie[4] == 0xf2 && ie[5] == 1) b->wpa1 = 1;
        else if (id == 221 && l >= 5 && ie[2] == 0 && ie[3] == 0x50 && ie[4] == 0xf2 && ie[5] == 2) b->wmm = 1;
        else if (id == 45 && l >= 26) { b->ht = 1; b->ht_cap = ie[2] | ie[3] << 8; b->ht_ampdu = ie[4]; memcpy(b->ht_mcs, ie + 5, 10); }
        read_ie(b, ie); ie += 2 + l;
    }
    if (!memcmp(b->bssid, W.bssid, 6)) { W.rssi = rssi; W.last_rx = ticks_ms(); }
}
static const u8 *scan_ies(int *n) {
    static const u8 ies[] = { 1, 8, 0x82, 0x84, 0x8b, 0x96, 0x0c, 0x12, 0x18, 0x24, 50, 4, 0x30, 0x48, 0x60, 0x6c };
    *n = sizeof ies; return ies;
}
/* name 0: every network that can be heard. With a name: ask for that one, the only way a hidden network shows itself */
static int scan_at;                                                     /* only this channel; 0: all of them */
static int do_scan(int ms, const char *name, int nlen) {
    static u8 m[1186]; int i, k = 0, ni; const u8 *ies = scan_ies(&ni); u64 end;
    memset(m, 0, sizeof m);
    m[0] = 1; m[1] = 0; m[2] = 1; m[3] = 1; m[4] = 0; m[5] = 2; m[6] = 1 << 5; m[7] = 1;
    if (name) { m[3] = 1 << 2; m[4] = 1; *(u32 *)(m + 8) = nlen; memcpy(m + 12, name, nlen); m[1185] = 1; }   /* ssid_type, ssids_num, ssids[0], ssid_type_ext: this name only */
    m[158] = 4;                                                       /* channel_type: the list below */
    for (i = 0; i < (int)(sizeof ch24 + sizeof ch5); i++, k++) {       /* first 32 channels, the rest in the "ext" list */
        int c = i < (int)sizeof ch24 ? ch24[i] : ch5[i - sizeof ch24], o; if (scan_at && c != scan_at) { k--; continue; } o = k < 32 ? 160 + k * 2 : 830 + (k - 32) * 2;
        m[o] = c > 14 ? 2 : 1; m[o + 1] = c;
    }
    m[159] = k < 32 ? k : 32; m[826] = k > 32 ? k - 32 : 0;
    *(u16 *)(m + 224) = ni; memcpy(m + 226, ies, ni);
    memset(m + 1110, 0xff, 6);                                        /* bssid: any */
    W.scan_done = 0;
    if (mcu_send(K_CE, 0x03, 0, 0, m, sizeof m, 0)) return 0;
    W.scanning = 1; end = ticks_ms() + ms;
    WAIT(W.scan_done, ms)
    W.scanning = 0;
    wlog("scan%s%s%s %s after %d ms, %d networks\n", name ? " for \"" : "", name ? name : "", name ? "\"" : "", W.scan_done ? "done" : "timed out", (int)(ticks_ms() - end + ms), nbss);
    return 1;
}

/* ================================================================ joining a network */
static int sta_rec_x(int wcid, int state, int newly, int enable) {                /* STA_REC_UPDATE for the access point (wcid 1) or our own entry (19) */
    u8 m[400]; int k = 8, ntlv = 0, wt, nw = 0; memset(m, 0, sizeof m);
    m[0] = 0; m[1] = wcid; m[4] = 1; m[5] = wcid == WCID_AP ? 0 : 0xe; m[6] = 0;
    if (wcid == WCID_AP && !enable) {                                 /* the access point leaves: basic block 'disconnected', empty WTBL */
        *(u16 *)(m + k) = 0; *(u16 *)(m + k + 2) = 20; *(u32 *)(m + k + 4) = 0x10002; m[k + 8] = 0; m[k + 9] = W.wmm; *(u16 *)(m + k + 10) = W.aid;
        memcpy(m + k + 12, W.bssid, 6); *(u16 *)(m + k + 18) = 1; k += 20; ntlv++;
        *(u16 *)(m + k) = 13; *(u16 *)(m + k + 2) = 12; m[k + 4] = wcid; m[k + 5] = 1; k += 12; ntlv++;
        *(u16 *)(m + 2) = ntlv;
        return mcu_send(K_UNI, 0x03, 0, 0, m, k, 1);
    }
    if (wcid == WCID_AP) {
        u16 legacy = 0, supp = 0; int i, j;
        static const int r24[] = { 2, 4, 11, 22, 12, 18, 24, 36, 48, 72, 96, 108 }, r5[] = { 12, 18, 24, 36, 48, 72, 96, 108 };
        for (i = 0; i < W.nrates; i++) { int r = W.rates[i] & 0x7f; const int *t = W.band ? r5 : r24; int n = W.band ? 8 : 12; for (j = 0; j < n; j++) if (t[j] == r) supp |= 1 << j; }
        legacy = W.band ? (u16)(supp << 6) : (u16)(((supp >> 4) & 0xff) << 6 | (supp & 0xf));
        *(u16 *)(m + k) = 0; *(u16 *)(m + k + 2) = 20; *(u32 *)(m + k + 4) = 0x10002; m[k + 8] = 2; m[k + 9] = W.wmm; *(u16 *)(m + k + 10) = W.aid;
        memcpy(m + k + 12, W.bssid, 6); *(u16 *)(m + k + 18) = 1 | (newly ? 2 : 0); k += 20; ntlv++;
        if (W.ht) { *(u16 *)(m + k) = 9; *(u16 *)(m + k + 2) = 8; *(u16 *)(m + k + 4) = W.ht_cap; k += 8; ntlv++; }      /* STA_REC_HT */
        k += fast_tlv(m + k, &ntlv);
        *(u16 *)(m + k) = 0x15; *(u16 *)(m + k + 2) = 12; *(u16 *)(m + k + 4) = W.basic; m[k + 6] = phy_bits(); m[k + 7] = W.ht ? W.ht_ampdu & 0x1f : 0; m[k + 9] = W.rssi > -110 && W.rssi < 0 ? 2 * W.rssi + 220 : 0; k += 12; ntlv++;
        *(u16 *)(m + k) = 1; *(u16 *)(m + k + 2) = 16; *(u16 *)(m + k + 4) = legacy; if (W.ht) memcpy(m + k + 6, W.ht_mcs, 10); k += 16; ntlv++;
        *(u16 *)(m + k) = 7; *(u16 *)(m + k + 2) = 12; m[k + 8] = state; if (W.vht) m[k + 9] = W.width | ((W.vht_rx >> 2 & 3) != 3) << 4; k += 12; ntlv++;
    }
    wt = k; *(u16 *)(m + k) = 13; k += 4; ntlv++;                    /* STA_REC_WTBL, with WTBL blocks inside */
    m[k] = wcid; m[k + 1] = 1; k += 8;                                /* wtbl_req_hdr: reset and set */
    *(u16 *)(m + k) = 0; *(u16 *)(m + k + 2) = 20; memcpy(m + k + 4, W.bssid, 6); m[k + 10] = wcid == WCID_AP ? 0 : 0xe; if (wcid == WCID_AP) m[k + 13] = W.wmm;
    if (wcid == WCID_AP) *(u16 *)(m + k + 16) = W.aid; k += 20; nw++;
    *(u16 *)(m + k) = 1; *(u16 *)(m + k + 2) = 12; m[k + 5] = 1; m[k + 6] = 1; m[k + 7] = 1; k += 12; nw++;
    *(u16 *)(m + k) = 6; *(u16 *)(m + k + 2) = 8; m[k + 4] = 1; m[k + 5] = 0; m[k + 6] = 1; k += 8; nw++;
    if (wcid == WCID_AP) {
        if (W.ht) { *(u16 *)(m + k) = 2; *(u16 *)(m + k + 2) = 12; m[k + 4] = 1; m[k + 5] = (W.ht_cap & 1); m[k + 6] = W.ht_ampdu & 3; if (W.vht && (W.vht_cap >> 23 & 7) > m[k + 6]) m[k + 6] = W.vht_cap >> 23 & 7; m[k + 7] = W.ht_ampdu >> 2 & 7; k += 12; nw++; }   /* WTBL_HT */
        if (W.vht) { *(u16 *)(m + k) = 3; *(u16 *)(m + k + 2) = 12; m[k + 4] = W.vht_cap >> 4 & 1; m[k + 6] = 1; k += 12; nw++; }      /* WTBL_VHT */
        *(u16 *)(m + k) = 13; *(u16 *)(m + k + 2) = 8; m[k + 4] = (W.ht_cap >> 2 & 3) == 1; k += 8; nw++;                      /* WTBL_SMPS */
    }
    *(u16 *)(m + wt + 2) = k - wt; *(u16 *)(m + wt + 4 + 2) = nw;
    *(u16 *)(m + 2) = ntlv;
    return mcu_send(K_UNI, 0x03, 0, 0, m, k, 1);
}
static int sta_rec(int wcid, int state, int newly) { return sta_rec_x(wcid, state, newly, 1); }
static int roc(int acquire, int ms) {
    u8 m[28]; memset(m, 0, sizeof m);
    if (acquire) {
        *(u16 *)(m + 4) = 0; *(u16 *)(m + 6) = 24; m[8] = 0; m[9] = 1; m[10] = W.chan; m[11] = 0; m[12] = W.band ? 2 : 1; m[13] = 0;
        m[14] = W.chan; m[15] = 0; m[16] = 0; m[17] = W.chan; m[18] = 0; m[19] = 0; *(u32 *)(m + 20) = ms; m[24] = 0xff;
        W.roc_granted = 0;
        return mcu_send(K_UNI, 0x27, 0, 0, m, 28, 0);
    }
    *(u16 *)(m + 4) = 1; *(u16 *)(m + 6) = 12; m[8] = 0; m[9] = 1; m[10] = 0xff;
    return mcu_send(K_UNI, 0x27, 0, 0, m, 16, 0);
}
static int set_key(int wcid, int keyid, const u8 *key, int len, int cipher) {
    u8 m[8 + 80]; memset(m, 0, sizeof m);
    m[1] = wcid; *(u16 *)(m + 2) = 1; m[4] = 1; m[5] = wcid == WCID_AP ? 0 : 0xe;
    *(u16 *)(m + 8) = 17; *(u16 *)(m + 10) = 44; m[12] = 0; m[13] = 1;
    m[16] = cipher; m[17] = 36; m[18] = keyid; m[19] = len; memcpy(m + 20, key, len);
    if (cipher == 4 && len == 32) { memcpy(m + 20 + 16, key + 24, 8); memcpy(m + 20 + 24, key + 16, 8); }   /* TKIP: RX/TX MIC keys swap */
    return mcu_send(K_UNI, 0x03, 0, 0, m, sizeof m, 1);
}
static int bss_state(int connected) {                              /* BSS_INFO basic + QoS, then the channel (RLM) */
    u8 b[4 + 32 + 8], rl[4 + 16];
    memset(b, 0, sizeof b); bss_basic(b + 4, 1, !connected, W.bssid);
    *(u16 *)(b + 36) = 15; *(u16 *)(b + 38) = 8; b[40] = W.wmm;
    if (mcu_send(K_UNI, 0x02, 0, 0, b, sizeof b, 1)) return 0;
    if (W.he) bss_he(connected);
    memset(rl, 0, sizeof rl); *(u16 *)(rl + 4) = 2; *(u16 *)(rl + 6) = 16;
    rl[8] = W.chan; rl[9] = W.center; rl[10] = 0; rl[11] = W.width; rl[12] = 2; rl[13] = 3; rl[14] = 1; rl[15] = W.width ? 4 : 0; rl[16] = W.chan < W.center ? 1 : W.chan > W.center ? 3 : 0; rl[17] = W.band;
    return mcu_send(K_UNI, 0x02, 0, 0, rl, sizeof rl, 1) == 0;
}
static int assoc_bss(void) { return bss_state(1); }
static void rxfilter_bit(int set, u32 bit) { u8 f[68]; memset(f, 0, sizeof f); f[4] = 2; *(u32 *)(f + 12) = bit; f[16] = set ? 1 : 2; mcu_send(K_CE, 0x0a, 0, 0, f, sizeof f, 0); }
static void beacon_watch(int on) {                                 /* as Linux at association: beacon interval and DTIM, stay awake */
    if (on) {
        u8 m[4 + 8], ps[4 + 8];
        memset(m, 0, sizeof m); *(u16 *)(m + 4) = 22; *(u16 *)(m + 6) = 8; *(u16 *)(m + 8) = W.bint; m[10] = W.dtim;
        mcu_send(K_UNI, 0x02, 0, 0, m, sizeof m, 1);
        memset(ps, 0, sizeof ps); *(u16 *)(ps + 4) = 21; *(u16 *)(ps + 6) = 8; ps[8] = 0;       /* power save off: the radio stays awake */
        mcu_send(K_UNI, 0x02, 0, 0, ps, sizeof ps, 1);
        rxfilter_bit(1, 1u << 11);                                   /* drop other networks' beacons */
    } else {
        u8 h[4] = { 0, 0, 0, 0 }; mcu_send(K_CE, 0x17, 0, 0, h, 4, 0);       /* SET_BSS_ABORT */
        rxfilter_bit(0, 1u << 11);
    }
}
static void hdr80211(u8 *f, int fc0, int fc1, const u8 *a1, const u8 *a3) { memset(f, 0, 24); f[0] = fc0; f[1] = fc1; memcpy(f + 4, a1, 6); memcpy(f + 10, W.mac, 6); memcpy(f + 16, a3, 6); }
static void mgmt_rx(const u8 *f, int len, int chan, int rssi) {
    int st = f[0] >> 4 & 15;
    if (memcmp(f + 4, W.mac, 6) || memcmp(f + 16, W.bssid, 6) || W.state == 0) return;
    if (st == 11 && len >= 30 && f[26] == 2) { W.auth_seen = 1; W.auth_status = f[28] | f[29] << 8; }
    else if ((st == 1 || st == 3) && len >= 30) { W.assoc_seen = 1; W.assoc_status = f[26] | f[27] << 8; W.aid = (f[28] | f[29] << 8) & 0x3fff; }
    else if (st == 13 && len >= 28 && f[24] == 3 && W.state >= 2) ba_frame(f, len);
    else if ((st == 12 || st == 10) && W.state >= 2) { W.lost = 1; snprintf(W.lost_why, sizeof W.lost_why, "the network sent %s, reason %d", st == 12 ? "deauthentication" : "disassociation", len >= 26 ? f[24] | f[25] << 8 : 0); }
}

/* ================================================================ WPA2-Personal (4-way handshake) */
static Wpa K;
static void eapol_send(const u8 *e, int len) {
    u8 f[600]; int n = 24;
    hdr80211(f, W.wmm ? 0x88 : 0x08, 0x01, W.bssid, W.bssid);
    if (W.wmm) { f[24] = 0; f[25] = 0; n = 26; qos_out++; }
    if (W.ptk_in) f[1] |= 0x40;
    memcpy(f + n, "\xaa\xaa\x03\x00\x00\x00\x88\x8e", 8); n += 8; memcpy(f + n, e, len); n += len;
    tx80211(f, n, WCID_AP, 1, W.ptk_in);
}
/* one EAPOL-Key frame from the access point; returns 1 or 2 when keys must be installed */
static int eapol_rx(const u8 *e, int len) {
    static u8 out[400]; u8 rnd[32]; char msg[120]; int olen = 0, r;
    random_bytes(rnd, 32);
    r = wpa_rx(&K, e, len, rnd, out, &olen, msg, sizeof msg);
    if (msg[0]) wlog("%s\n", msg);
    if (olen) eapol_send(out, olen);
    if (K.bad_mic) { W.lost = 2; strcpy(W.lost_why, "the password seems to be wrong"); }
    return r == 1 || r == 2 ? r : 0;
}
static void install_keys(int what) {
    int gc = K.gtk_len == 32 ? 4 : 5;
    if (what == 1) { int r = set_key(WCID_AP, 0, K.ptk + 32, 16, 5); wlog("pairwise key: %s\n", r ? "refused" : "in place"); W.ptk_in = !r; }
    if (K.gtk_len) { int r = set_key(WCID_OWN, K.gtk_id, K.gtk, K.gtk_len, gc); wlog("group key %d: %s\n", K.gtk_id, r ? "refused" : "in place"); }
}

/* ================================================================ data */
static void data_rx(const u8 *f, int len, int hdr_trans, int decrypted, int amsdu) {
    u8 *q; int hl, st, n, i, tid = -1, seq = 0;
    if (hdr_trans) {
        if (len < 14) return;
        if (f[12] == 0x88 && f[13] == 0x8e) { if (len - 14 <= (int)sizeof eapol_pend) { memcpy(eapol_pend, f + 14, len - 14); eapol_len = len - 14; } return; }
        if (W.state < 3) return;
        if ((i = buf_take()) < 0) return; q = pool + i * BUFB; n = len > 1600 ? 1600 : len; memcpy(q, f, n); if (!(f[0] & 1)) tid = card_tid, seq = card_seq;
    } else {
        st = f[0] >> 4 & 15;
        if ((f[1] & 3) != 2 || (st & 4) || memcmp(f + 4, W.mac, 6) && !(f[4] & 1)) return;   /* only from the AP, with data */
        if ((f[1] & 0x40) && !decrypted) return;
        if ((st & 8) && !(f[4] & 1)) tid = f[24] & 15, seq = (f[22] | f[23] << 8) >> 4;
        hl = 24 + ((st & 8) ? 2 : 0) + ((st & 8) && (f[1] & 0x80) ? 4 : 0);
        if (amsdu || ((st & 8) && (f[24] & 0x80))) {                  /* one A-MSDU subframe: [2 bytes the card adds] DA SA length, then the payload */
            static u8 sub[1700]; const u8 *s0 = f + hl + (amsdu ? 2 : 0); int sl = len - hl - (amsdu ? 2 : 0);
            if (sl < 14 + 8 || hl + 14 > (int)sizeof sub) return;
            memcpy(sub, f, hl); memcpy(sub + 4, s0, 6); memcpy(sub + 16, s0 + 6, 6);      /* as a plain frame: address 1 = DA, 3 = SA */
            if (sl - 14 > (int)sizeof sub - hl) return;
            memcpy(sub + hl, s0 + 14, sl - 14); f = sub; len = hl + sl - 14;
        }
        if (len < hl + 8 || memcmp(f + hl, "\xaa\xaa\x03\x00\x00\x00", 6)) return;
        if (!memcmp(f + 16, W.mac, 6)) return;                         /* our own broadcast coming back */
        if (f[hl + 6] == 0x88 && f[hl + 7] == 0x8e) { int el = len - hl - 8; if (el <= (int)sizeof eapol_pend) { memcpy(eapol_pend, f + hl + 8, el); eapol_len = el; } return; }
        if (W.state < 3) return;
        if ((i = buf_take()) < 0) return; q = pool + i * BUFB; n = len - hl - 8 + 14; if (n > 1600) n = 1600;
        memcpy(q, f + 4, 6); memcpy(q + 6, f + 16, 6); memcpy(q + 12, f + hl + 6, n - 12);
    }
    W.rxn++; plen[i] = n; frame_in(i, tid, seq, amsdu);
}
static int w_send(Nic *nic, const u8 *e, int len) {
    u8 f[1600 + 40]; int n = 24;
    if (W.state < 3 || len < 14 || len > 1514) return 0;
    hdr80211(f, W.wmm ? 0x88 : 0x08, 0x01, W.bssid, e); if (W.ptk_in) f[1] |= 0x40;
    memcpy(f + 10, W.mac, 6);
    if (W.wmm) { f[24] = 0; f[25] = 0; n = 26; qos_out++; }
    memcpy(f + n, "\xaa\xaa\x03\x00\x00\x00", 6); n += 6; memcpy(f + n, e + 12, len - 12); n += len - 12;
    W.txn++;
    return tx80211(f, n, WCID_AP, 0, W.ptk_in);
}
static int w_recv(Nic *nic, u8 *f, int cap) {
    int n, i;
    if (!in_mcu && pq_n < 256) { rx_poll(); ba_tick(); } rb_late();
    if (!pq_n) return 0;
    i = pq[pq_h]; pq_h = (pq_h + 1) & (NBUF - 1); pq_n--; n = plen[i] < cap ? plen[i] : cap; memcpy(f, pool + i * BUFB, n); buf_free(i);
    return n;
}
void wifi_gone(const char *why) { if (W.state == 3 && !W.lost) W.lost = 1, snprintf(W.lost_why, sizeof W.lost_why, "%s", why); }      /* net.c found out */
static int w_alive(Nic *nic) { return W.up && W.state == 3; }
static int w_link(Nic *nic) { return W.state == 3; }

/* ================================================================ connect, keep connected */
static struct { char ssid[33]; int ssid_len; u8 pmk[32]; int have, auto_on, hidden, chan; u8 ap[6]; } S;     /* the saved network; chan, ap: where it was the last time, chan 0: not known */
static int band_of(int chan) { return chan > 14; }
static Bss *pick(const char *ssid, int len) {
    Bss *best = 0; int i;
    for (i = 0; i < nbss; i++) if (bss[i].ssid_len == len && !memcmp(bss[i].ssid, ssid, len) && (!best || bss[i].rssi > best->rssi)) best = &bss[i];
    return best;
}
static Bss *pick_loose(const char *ssid) {                            /* a typed name: any case, and ' for the curly apostrophe iPhones use */
    Bss *best = 0; int i, j, k;
    for (i = 0; i < nbss; i++) {
        const char *a = bss[i].ssid, *b = ssid;
        for (j = k = 0; a[j] && b[k]; ) {
            if (!strncmp(a + j, "\xe2\x80\x99", 3) && b[k] == '\'') { j += 3; k++; continue; }
            if (tolower((u8)a[j]) != tolower((u8)b[k])) break;
            j++; k++;
        }
        if (!a[j] && !b[k] && (!best || bss[i].rssi > best->rssi)) best = &bss[i];
    }
    return best;
}
static int joinable(Bss *b, char *why, int n) {
    if (b->rsn && !b->psk && !b->psk256) { snprintf(why, n, "%s", b->sae ? "the network is WPA3-only (SAE), which sildenOS cannot do yet" : "the network does not use a password (enterprise login)"); return 0; }
    if (b->rsn && !b->pairwise_ccmp) { snprintf(why, n, "the network only offers TKIP encryption"); return 0; }
    if (b->rsn && b->mfpr) { snprintf(why, n, "the network requires protected management frames (WPA3), which sildenOS cannot do yet"); return 0; }
    if (!b->rsn && (b->wpa1 || b->privacy)) { snprintf(why, n, "the network uses old WPA1/WEP security"); return 0; }
    return 1;
}
static void leave_bss(const char *why);
static int connect_one(Bss *b, const u8 *pmk, char *why, int wn) {
    u8 f[400]; int n, tries, i; u64 end;
    if (W.in_fw) leave_bss("joining again");
    W.state = 1; memcpy(W.bssid, b->bssid, 6); memcpy(W.ssid, b->ssid, 33); W.ssid_len = b->ssid_len; W.chan = b->chan; W.band = band_of(b->chan);
    W.bint = b->bint ? b->bint : 100; W.dtim = b->dtim ? b->dtim : 1; W.aid = 0; W.secure = b->rsn; W.ptk_in = 0; W.lost = 0; W.rssi = b->rssi;
    W.auth_seen = W.auth_status = W.assoc_seen = W.assoc_status = 0;   /* answers to an earlier join do not count */
    W.nrates = b->nrates; for (i = 0; i < b->nrates; i++) W.rates[i] = b->rates[i]; W.basic = 0;
    W.wmm = b->wmm; ba_reset(); W.rate = 0; agree(b);               /* 802.11n needs WMM (QoS) */
    if (W.ht) { W.ht_cap = (b->ht_cap & our_ht() & ~0x000c) | (b->ht_cap & 0x000c); W.ht_ampdu = b->ht_ampdu;
        for (i = 0; i < 10; i++) W.ht_mcs[i] = b->ht_mcs[i] & (i < 2 ? 0xff : 0); }
    for (i = 0; i < b->nrates; i++) if (b->rates[i] & 0x80) {
        static const int r24[] = { 2, 4, 11, 22, 12, 18, 24, 36, 48, 72, 96, 108 }, r5[] = { 12, 18, 24, 36, 48, 72, 96, 108 }; int j;
        for (j = 0; j < (W.band ? 8 : 12); j++) if ((W.band ? r5 : r24)[j] == (b->rates[i] & 0x7f)) W.basic |= 1 << j;
    }
    memset(&K, 0, sizeof K); if (pmk) memcpy(K.pmk, pmk, 32); K.akm = b->psk ? 2 : 6; memcpy(K.aa, b->bssid, 6); memcpy(K.spa, W.mac, 6);
    if (b->rsn) { u8 *p = K.ie; *p++ = 48; *p++ = 20; *p++ = 1; *p++ = 0; *p++ = 0; *p++ = 0x0f; *p++ = 0xac; *p++ = b->group ? b->group : 4;
        *p++ = 1; *p++ = 0; *p++ = 0; *p++ = 0x0f; *p++ = 0xac; *p++ = 4; *p++ = 1; *p++ = 0; *p++ = 0; *p++ = 0x0f; *p++ = 0xac; *p++ = K.akm; *p++ = 0; *p++ = 0; K.ie_len = 22; }
    eapol_len = 0;
    wlog("joining \"%s\" %02x:%02x:%02x:%02x:%02x:%02x channel %d, signal %d dBm, %s, %s%s\n", W.ssid, W.bssid[0], W.bssid[1], W.bssid[2], W.bssid[3], W.bssid[4], W.bssid[5], W.chan, W.rssi, b->rsn ? (K.akm == 2 ? "WPA2-PSK" : "WPA2-PSK-SHA256") : "open",
         level_now(), W.wmm ? " WMM" : "");
    { char t[80]; int j, o = 0; for (j = 0; j < b->nrates && o < 70; j++) o += snprintf(t + o, sizeof t - o, "%s%d%s", j ? " " : "", (b->rates[j] & 0x7f) / 2, b->rates[j] & 0x80 ? "*" : ""); t[o] = 0; wlog("its rates (Mbit/s, * required): %s\n", t); }
    if (b->ht) wlog("its 802.11n: capabilities %04x, A-MPDU %02x, MCS %02x %02x\n", b->ht_cap, b->ht_ampdu, b->ht_mcs[0], b->ht_mcs[1]);
    wlog("it offers: %s%s%s%s, %d MHz; we take %s, %d MHz around channel %d\n", b->ht ? "802.11n" : "nothing new", b->vht ? " ac" : "", b->he ? " ax" : "", b->vht ? "" : " (no ac)", b->vht_width ? 80 : b->second ? 40 : 20, level_now(), 20 << W.width, W.center);
    if (sta_rec(WCID_AP, 0, 1)) {                                     /* left over from before: clear and try once more */
        W.in_fw = 1; leave_bss("the firmware still had the old entry"); W.state = 1; memcpy(W.bssid, b->bssid, 6);
        if (sta_rec(WCID_AP, 0, 1)) { snprintf(why, wn, "firmware refused the access point entry"); goto fail; }
    }
    W.in_fw = 1;
    roc(1, 4000);
    WAIT(W.roc_granted, 1500)
    wlog("channel %d %s\n", W.chan, W.roc_granted ? "granted" : "not granted in time, trying anyway");
    for (tries = 0; tries < 4 && !W.auth_seen; tries++) {
        hdr80211(f, 0xb0, 0, W.bssid, W.bssid); memset(f + 24, 0, 6); f[26] = 1;
        tx80211(f, 30, WCID_AP, 1, 0);
        WAIT(W.auth_seen, 400)
    }
    if (!W.auth_seen) { snprintf(why, wn, "the access point did not answer (authentication)"); goto fail; }
    if (W.auth_status) { snprintf(why, wn, "the access point refused authentication (status %d)", W.auth_status); goto fail; }
    wlog("authenticated\n");
    for (tries = 0; tries < 3 && !W.assoc_seen; tries++) {
        u16 cap = 0x0001 | (b->rsn || b->privacy ? 0x0010 : 0) | 0x0020 | (W.band ? 0 : 0x0400);
        hdr80211(f, 0x00, 0, W.bssid, W.bssid); n = 24;
        f[n++] = cap; f[n++] = cap >> 8; f[n++] = 10; f[n++] = 0;
        f[n++] = 0; f[n++] = W.ssid_len; memcpy(f + n, W.ssid, W.ssid_len); n += W.ssid_len;
        if (W.band) { static const u8 r5[] = { 1, 8, 12, 18, 24, 36, 48, 72, 96, 108 }; memcpy(f + n, r5, sizeof r5); n += sizeof r5; }     /* our rates, not theirs */
        else { static const u8 r24[] = { 1, 8, 2, 4, 11, 22, 12, 18, 24, 36, 50, 4, 48, 72, 96, 108 }; memcpy(f + n, r24, sizeof r24); n += sizeof r24; }
        if (b->rsn) { memcpy(f + n, K.ie, K.ie_len); n += K.ie_len; }
        n += our_ies(f + n);
        if (W.wmm) { static const u8 wmm[] = { 221, 7, 0x00, 0x50, 0xf2, 0x02, 0x00, 0x01, 0x00 }; memcpy(f + n, wmm, sizeof wmm); n += sizeof wmm; }
        tx80211(f, n, WCID_AP, 1, 0);
        WAIT(W.assoc_seen, 600)
    }
    if (!W.assoc_seen) { snprintf(why, wn, "the access point did not answer (association)"); goto fail; }
    if (W.assoc_status) {
        int st = W.assoc_status;
        snprintf(why, wn, "the access point refused to associate (status %d%s)", st,
                 st == 18 ? ": it requires speeds this driver did not offer" : st == 27 ? ": it requires 802.11n" : st == 31 || st == 30 ? ": it wants protected management frames" :
                 st == 17 ? ": it is full" : st == 43 || st == 40 || st == 41 || st == 42 ? ": it does not accept this security setting" : "");
        goto fail;
    }
    wlog("associated, AID %d\n", W.aid);
    W.state = 2;
    assoc_bss();
    rmw(WTBL_UPDATE, 0x3ff, WCID_AP | (1u << 12)); poll(WTBL_UPDATE, 1u << 31, 0, 50);
    sta_rec(WCID_AP, 2, 0); sta_rec(WCID_OWN, 2, 1); set_edca(); beacon_watch(1);
    if (b->rsn) {
        int r = 0;
        end = ticks_ms() + 6000;
        while (!K.done && W.lost != 2) {
            int late = ticks_ms() >= end; rx_poll();
            if (eapol_len) { int l = eapol_len; static u8 e[600]; memcpy(e, eapol_pend, l); eapol_len = 0; r = eapol_rx(e, l); if (r == 1) break; }
            if (late) break; snooze();
        }
        if (!K.done) { snprintf(why, wn, "%s", W.lost == 2 ? "the password is wrong" : "the access point did not finish the key handshake"); goto fail; }
        doze(20); rx_poll();
        install_keys(1);
    }
    roc(0, 0);
    W.state = 3; W.connected_at = ticks_ms(); W.last_rx = ticks_ms(); W.lost = 0; W.rxn = W.txn = 0; W.bl_at = 0;
    wlog("connected\n"); log_save();
    return 1;
fail:
    wlog("join failed: %s\n", why); leave_bss("join failed"); roc(0, 0); W.state = 0; memset(W.bssid, 0, 6); log_save();
    return 0;
}
/* the newest standard first. A network that refuses it, or where it does not work, is tried with an older one */
static int connect_to(Bss *b, const u8 *pmk, char *why, int wn) {
    static u8 last[6]; if (memcmp(last, b->bssid, 6)) memcpy(last, b->bssid, 6), std_now = std_want; if (std_now > std_want) std_now = std_want;
    for (;;) { if (connect_one(b, pmk, why, wn)) return 1; if (!W.assoc_seen || W.assoc_status == 17 || !std_now || !b->ht || !W.assoc_status && !(S.have && !strcmp(S.ssid, b->ssid) && pmk && !memcmp(S.pmk, pmk, 32))) return 0;      /* the handshake failed: the password, unless it is the saved one */ std_now--; wlog("trying it with 802.11%s\n", level_name[std_now]); }
}
/* tell the firmware the access point is gone (Linux: sta_remove + bss disable + beacon filter off) */
/* Hidden networks that did not say their name even when asked (on radar channels the card may only listen, so it cannot
 * ask): the strongest ones that can be joined. secured: 1 WPA2, 0 open, -1 both */
static u8 no_[16][6]; static int nno;                                   /* those that did not take the name in this round */
static int refused(const u8 *a) { int i; for (i = 0; i < nno; i++) if (!memcmp(no_[i], a, 6)) return 1; return 0; }
static int unnamed(Bss **o, int max, int secured) {
    int i, j, n = 0; char why[160];
    for (i = 0; i < nbss; i++) {
        Bss *b = &bss[i];
        if (b->ssid_len || refused(b->bssid) || !joinable(b, why, sizeof why) || (secured >= 0 && (b->rsn != 0) != secured)) continue;
        for (j = n < max ? n++ : max; j > 0 && o[j - 1]->rssi < b->rssi; j--) if (j < max) o[j] = o[j - 1];
        if (j < max) o[j] = b;
    }
    return n;
}
/* join each of them by the given name: only the right one accepts it */
static int join_unnamed(const char *name, int nlen, const u8 *pmk, int secured, char *why, int wn) {
    Bss *c[4]; int i, n = unnamed(c, 4, secured);
    snprintf(why, wn, "no network answered to that name");
    for (i = 0; i < n; i++) {
        Bss *b = c[i];
        wlog("trying the name on hidden network %d of %d\n", i + 1, n);
        memcpy(b->ssid, name, nlen); b->ssid[nlen] = 0; b->ssid_len = nlen;
        if (connect_to(b, pmk, why, wn)) return 1;
        if (W.assoc_seen && !W.assoc_status) return 0;               /* it took the name: the problem is another one (the password) */
        b->ssid[0] = 0; b->ssid_len = 0; if (nno < 16) memcpy(no_[nno++], b->bssid, 6);
    }
    if (n) snprintf(why, wn, "none of the %d hidden network%s here accepted that name", n, n == 1 ? "" : "s");
    return 0;
}
static void leave_bss(const char *why) {
    if (!W.in_fw) return;
    wlog("leaving the network (%s); this connection: %u data frames in, %u out, %d s\n", why, W.rxn, W.txn, W.connected_at ? (int)((ticks_ms() - W.connected_at) / 1000) : 0);
    roc(0, 0);
    if (W.state >= 2) beacon_watch(0);
    sta_rec_x(WCID_AP, 0, 0, 0);
    rmw(WTBL_UPDATE, 0x3ff, WCID_AP | (1u << 12)); poll(WTBL_UPDATE, 1u << 31, 0, 50);
    bss_state(0);
    ba_reset(); W.in_fw = 0; W.state = 0; W.ptk_in = 0; W.bl_at = 0; W.aid = 0; memset(W.bssid, 0, 6);
}
static void disconnect(void) {
    if (W.state >= 2) { u8 f[26]; hdr80211(f, 0xc0, 0, W.bssid, W.bssid); f[24] = 3; f[25] = 0; tx80211(f, 26, WCID_AP, 1, W.ptk_in); sleep_ms(20); }
    leave_bss("asked to");
    W.state = 0;
}

/* ================================================================ settings */
static void hexs(const u8 *p, int n, char *o) { int i; for (i = 0; i < n; i++) sprintf(o + 2 * i, "%02x", p[i]); o[2 * n] = 0; }
static int unhex(const char *h, u8 *o, int max) { int n = 0; while (h[0] && h[1] && n < max) { unsigned v; char t[3] = { h[0], h[1], 0 }; v = strtoul(t, 0, 16); o[n++] = v; h += 2; } return n; }
static char cfg_state[16] = "";
static void cfg_save(void) {
    char b[480], sh[70], ph[70], at[40] = "", ah[14];
    if (sys.readonly) return;
    hexs((u8 *)S.ssid, S.ssid_len, sh); hexs(S.pmk, 32, ph);
    if (S.have && S.chan) hexs(S.ap, 6, ah), snprintf(at, sizeof at, "ap=%s\nchan=%d\n", ah, S.chan);
    snprintf(b, sizeof b, "state=%s\ncountry=%s\nauto=%d\nhidden=%d\nstandard=%s\n%s%s%s%s%s%s", cfg_state[0] ? cfg_state : "ok", country, S.auto_on, S.hidden, level_name[std_want], at,
             S.have ? "ssid=" : "", S.have ? sh : "", S.have ? "\npmk=" : "", S.have ? ph : "", S.have ? "\n" : "");
    write_note("/system/wifi.cfg", b);
}
static void cfg_load(void) {
    char *t = read_file("/system/wifi.cfg", 0), v[80];
    memset(&S, 0, sizeof S); S.auto_on = 1;
    if (!t) return;
    if (cfg_get(t, "state", v, sizeof v)) snprintf(cfg_state, sizeof cfg_state, "%s", v);
    if (cfg_get(t, "country", v, sizeof v) && strlen(v) == 2) { country[0] = toupper(v[0]); country[1] = toupper(v[1]); }
    if (cfg_get(t, "auto", v, sizeof v)) S.auto_on = atoi(v);
    if (cfg_get(t, "hidden", v, sizeof v)) S.hidden = atoi(v);
    if (cfg_get(t, "standard", v, sizeof v)) { int i; for (i = 0; i < 4; i++) if (!strcmp(v, level_name[i])) std_want = i; }
    if (cfg_get(t, "ssid", v, sizeof v)) { S.ssid_len = unhex(v, (u8 *)S.ssid, 32); S.ssid[S.ssid_len] = 0; }
    if (cfg_get(t, "pmk", v, sizeof v) && unhex(v, S.pmk, 32) == 32 && S.ssid_len) S.have = 1;
    if (cfg_get(t, "ap", v, sizeof v) && unhex(v, S.ap, 6) == 6 && cfg_get(t, "chan", v, sizeof v)) S.chan = atoi(v);
    free(t);
}

/* ================================================================ public */
static Nic wnic; static int tried, started, backoff = 30000; static u64 next_try;
static int start(int quiet) {
    int ok;
    if (W.up) return 1;
    cfg_load();
    snprintf(cfg_state, sizeof cfg_state, "trying"); cfg_save();
    ok = bring_up(); bt_rest(0);
    snprintf(cfg_state, sizeof cfg_state, "ok"); cfg_save();
    log_save();
    if (!ok) { halt_dma(); W.up = 0; if (!quiet) printf(T_BAD "Wi-Fi: %s" T_TEXT "\n", W.why); }
    started = 1;
    return ok;
}
static void found_at(void) { if (S.chan == W.chan && !memcmp(S.ap, W.bssid, 6)) return; S.chan = W.chan; memcpy(S.ap, W.bssid, 6); cfg_save(); }      /* for the next start */
static int join_saved(int quiet) {
    Bss *b; char why[160];
    if (!S.have) return 0;
    nbss = nno = 0;
    /* First where it was the last time. A router often has several hidden networks, and a look at all channels does not find each of them every time: then only the wrong one was asked, and Wi-Fi stayed off */
    if (S.chan) {
        int r, i; for (r = 0, b = 0; r < 3 && !b; r++) { scan_at = S.chan; do_scan(1500, S.ssid, S.ssid_len); scan_at = 0; for (i = 0; i < nbss; i++) if (!memcmp(bss[i].bssid, S.ap, 6) && (!bss[i].ssid_len || (bss[i].ssid_len == S.ssid_len && !memcmp(bss[i].ssid, S.ssid, S.ssid_len)))) b = &bss[i]; }
        wlog("the access point of the last time, channel %d: %s\n", S.chan, b ? "there" : "not heard");
        if (b && joinable(b, why, sizeof why)) { int was = b->ssid_len; memcpy(b->ssid, S.ssid, 33); b->ssid_len = S.ssid_len; if (connect_to(b, S.pmk, why, sizeof why)) { if (!quiet) printf(T_OK "Wi-Fi: connected to \"%s\"." T_TEXT " Getting an address ...\n", S.ssid); return 1; } if (!was) b->ssid[0] = 0, b->ssid_len = 0; }
    }
    { int r, sec = 0; for (r = 0; r < 32; r++) sec |= S.pmk[r]; for (r = 0; ; r++) { if (S.hidden) do_scan(6000, S.ssid, S.ssid_len); else do_scan(6000, 0, 0); if (pick(S.ssid, S.ssid_len) || r == 2 || (!S.hidden && r)) break;
        if (S.hidden && unnamed(&b, 1, sec != 0) && join_unnamed(S.ssid, S.ssid_len, S.pmk, sec != 0, why, sizeof why)) { found_at(); if (!quiet) printf(T_OK "Wi-Fi: connected to \"%s\"." T_TEXT " Getting an address ...\n", S.ssid); return 1; } if (S.hidden && W.assoc_seen && !W.assoc_status) break; } }
    b = pick(S.ssid, S.ssid_len);
    if (!b && S.hidden) {
        int i, sec = 0; for (i = 0; i < 32; i++) sec |= S.pmk[i];     /* an open network is saved with an empty key */
        if (unnamed(&b, 1, sec != 0)) {
            if (!quiet) printf(T_SUB "Wi-Fi: joining \"%s\" (hidden) ..." T_TEXT "\n", S.ssid);
            if (join_unnamed(S.ssid, S.ssid_len, S.pmk, sec != 0, why, sizeof why)) { found_at(); if (!quiet) printf(T_OK "Wi-Fi: connected to \"%s\"." T_TEXT " Getting an address ...\n", S.ssid); return 1; }
            log_save(); if (!quiet) printf(T_GW "Wi-Fi: \"%s\": %s." T_TEXT "\n", S.ssid, why);
            return 0;
        }
        b = 0;
    }
    if (!b) { wlog("\"%s\" not found in the scan\n", S.ssid); log_save(); if (!quiet) printf(T_GW "Wi-Fi: \"%s\" is not in range." T_TEXT "\n", S.ssid); return 0; }
    if (!joinable(b, why, sizeof why)) { if (!quiet) printf(T_BAD "Wi-Fi: %s" T_TEXT "\n", why); return 0; }
    if (!quiet) printf(T_SUB "Wi-Fi: joining \"%s\" (channel %d) ..." T_TEXT "\n", S.ssid, b->chan);
    if (!connect_to(b, S.pmk, why, sizeof why)) { if (!quiet) printf(T_BAD "Wi-Fi: %s" T_TEXT "\n", why); return 0; }
    found_at(); if (!quiet) printf(T_OK "Wi-Fi: connected to \"%s\"." T_TEXT " Getting an address ...\n", S.ssid);
    return 1;
}
/* the network stack asks for an adapter */
Nic *wifi_nic(void) {
    if (W.state != 3) return 0;
    memset(&wnic, 0, sizeof wnic);
    snprintf(wnic.name, sizeof wnic.name, "Wi-Fi %s", W.ssid); snprintf(wnic.kind, sizeof wnic.kind, "%s driver", card_name());
    memcpy(wnic.mac, W.mac, 6); wnic.send = w_send; wnic.recv = w_recv; wnic.alive = w_alive; wnic.link = w_link;
    return &wnic;
}
/* Starting the card, joining and listening take seconds, most of it waiting: that is done by a fiber (fiber.c), so keys, the screen and Firefox go
 * on. While it is at work (job), nobody else gives the card orders. */
enum { J_START = 1, J_AGAIN, J_LOOK, J_LATE }; static int job, fails, late_;
static void work(void *a) {
    if (job == J_START) { int ok = start(0) && join_saved(0); if (!ok) fails = 1; next_try = ticks_ms() + (ok ? 20000 : halted ? 100 : 2000); }      /* the first time is often just too early */
    else if (job == J_AGAIN) { if (join_saved(1)) backoff = 30000; else { if (fails++ > 1 && (backoff *= 2) > 60000) backoff = 60000; } next_try = ticks_ms() + backoff; }
    else if (job == J_LATE) { int ok; gentle = late_ > 3; ok = start(1); gentle = 0;      /* after three times Bluetooth is not the reason, and is left alone */
        wlog("the card was started once more, number %d: %s\n", late_, ok ? "it is there" : W.why); if (ok) printf(T_OK "Wi-Fi: the card is there now." T_TEXT "\n"), join_saved(1); log_save(); next_try = ticks_ms() + (ok ? 5000 : halted ? 100 : late_ < 6 ? 1000 : late_ < 20 ? 10000 : 120000); }
    else do_scan(3000, 0, 0);
    job = 0;
}
static void died(void *a) { gentle = 0; bt_rest(0); job = in_mcu = want_seq = W.scanning = 0; if (W.state < 3) W.state = 0; started = 1; next_try = ticks_ms() + 60000; }      /* it crashed, or was stopped with Ctrl+C */
static void begin(int j) { Fib *f; job = j; f = fib_go(work, 0); if (f) fib_dead(f, died); else work(0); }
/* from reboot(): the PC goes off as it should, in the middle of a start of the card. That is no reason to leave the card alone next time */
void wifi_note(void) { if (!strcmp(cfg_state, "trying")) { snprintf(cfg_state, sizeof cfg_state, "ok"); cfg_save(); } }
static void settle(void) { if (job && !fib_on()) { printf(T_SUB "One moment, Wi-Fi is busy ..." T_TEXT "\n"); while (job) { check_break(); fib_run(); drowse(1000); } } }      /* a command wants the card */
/* called often: keeps the connection alive, handles key updates, reconnects */
void wifi_tick(void) {
    u64 t = ticks_ms();
    if (in_mcu || job) return; if (log_due && t > log_due) log_save();
    if (!started) {
        if (t < 3000 || sys.safemode || sys.installer || tried) return;          /* installer mode: only "wifi on" starts it */
        tried = 1; cfg_load();
        if (!S.have || !S.auto_on) return;
        if (!strcmp(cfg_state, "trying")) { snprintf(cfg_state, sizeof cfg_state, "off"); cfg_save(); printf(T_GW "Wi-Fi: the last start stopped while starting the card; type " T_HI "wifi on" T_GW " to try again." T_TEXT "\n"); return; }
        if (!strcmp(cfg_state, "off")) return;
        begin(J_START);
        return;
    }
    /* a card that did not start is not given up: asked a while later it does (seen on the Gigabyte B650E EAGLE WIFI6E, where the graphics card was being started at the same time) */
    if (!W.up) { if (pci && S.have && S.auto_on && late_ < 30 && t > next_try) late_++, begin(J_LATE); return; }
    rx_poll(); ba_tick();
    if (eapol_len && W.state == 3) { static u8 e[600]; int l = eapol_len, r; memcpy(e, eapol_pend, l); eapol_len = 0; r = eapol_rx(e, l); if (r) install_keys(r); }
    if (W.state == 3 && W.bl_at && !W.lost) {                       /* beacons lost? ask the access point before giving up */
        if (W.last_rx > W.bl_at) { wlog("the access point answered: still connected\n"); W.bl_at = 0; }
        else if (W.bl_probed < 3 && t - W.bl_at >= (u64)W.bl_probed * 700) {
            u8 f[80]; int n = 24; hdr80211(f, 0x40, 0, W.bssid, W.bssid);
            f[n++] = 0; f[n++] = W.ssid_len; memcpy(f + n, W.ssid, W.ssid_len); n += W.ssid_len;
            { static const u8 r[] = { 1, 8, 0x82, 0x84, 0x8b, 0x96, 0x0c, 0x12, 0x18, 0x24 }; memcpy(f + n, r, sizeof r); n += sizeof r; }
            tx80211(f, n, WCID_AP, 1, 0); W.bl_probed++;
        }
        else if (t - W.bl_at > 2500) { W.lost = 1; strcpy(W.lost_why, "the access point stopped answering"); }
    }
    if (W.state == 3 && !W.lost && std_now && !net_online() && t - W.connected_at > 20000 && t - W.connected_at < 25000) { W.lost = 1; strcpy(W.lost_why, "no address from it"); }      /* joined, but nothing gets through: with an older standard then */
    if (W.state == 3 && W.lost) {                                  /* beacons really gone, or a deauthentication */
        wlog("connection lost: %s\n", W.lost_why); if (t - W.connected_at < 25000 && std_now) std_now--, wlog("it did not last: next time with 802.11%s\n", level_name[std_now]); log_save();
        printf(T_GW "Wi-Fi: connection lost (%s)." T_TEXT "\n", W.lost_why);
        leave_bss("connection lost"); W.lost = 0; next_try = t + 3000; backoff = 15000;
    }
    if (W.state == 0 && S.have && S.auto_on && t > next_try) begin(J_AGAIN);      /* try again: 30 s, later every minute */
}

/* the card is on its way, or will be in a moment: nothing else that is large should start meanwhile (nv_auto) */
int wifi_starting(void) { if (sys.safemode || sys.installer || started) return 0; return job == J_START || (!tried && ticks_ms() < 5000); }
int wifi_begun(void) { return tried || started || ticks_ms() > 5000; }      /* the card is being started, or will not be */
/* for the log: is there nothing more to wait for? Connected, not found twice, or no network to join */
int wifi_settled(void) {
    if (sys.safemode || sys.installer) return 1; if (!tried && !started) return ticks_ms() > 5000; if (job) return 0; if (!S.have || !S.auto_on || !started || !W.up) return 1; return W.state == 3 ? net_online() : W.state == 0 && fails > 1;
}

static int ask_secret(const char *prompt, char *out, int max) {
    int n = 0; Key k;
    printf("%s", prompt);
    for (;;) {
        k = getkey(-1);
        if (k.key == K_ESC || (k.ctrl && k.ch == 'c')) { printf("\n"); return -1; }
        if (k.ch == '\n') { printf("\n"); out[n] = 0; return n; }
        if (k.ch == 8) { if (n) { n--; printf("\b \b"); } continue; }
        if (k.ch >= 32 && n < max - 1) {
            if (k.ch < 128) out[n++] = k.ch;
            else if (k.ch < 0x800 && n < max - 2) { out[n++] = 0xc0 | k.ch >> 6; out[n++] = 0x80 | (k.ch & 63); }
            else if (n < max - 3) { out[n++] = 0xe0 | k.ch >> 12; out[n++] = 0x80 | (k.ch >> 6 & 63); out[n++] = 0x80 | (k.ch & 63); }
            printf("*");
        }
    }
}
static const char *sec_name(Bss *b) { return b->rsn ? (b->sae && !b->psk ? "WPA3" : b->sae ? "WPA2/3" : (b->psk || b->psk256) ? "WPA2" : "802.1X") : b->wpa1 ? "WPA1" : b->privacy ? "WEP" : "open"; }
static void list_networks(void) {
    int i, j, idx[64];
    for (i = 0; i < nbss; i++) idx[i] = i;
    for (i = 0; i < nbss; i++) for (j = i + 1; j < nbss; j++) if (bss[idx[j]].rssi > bss[idx[i]].rssi) { int t = idx[i]; idx[i] = idx[j]; idx[j] = t; }
    printf(T_SUB "   #  SIGNAL   CH  SECURITY  NAME" T_TEXT "\n");
    for (i = 0; i < nbss; i++) { Bss *b = &bss[idx[i]];
        printf("  %2d  %4d dBm %3d  %-8s  %s%s\n", i + 1, b->rssi, b->chan, sec_name(b), b->ssid_len ? b->ssid : T_SUB "(hidden)" T_TEXT, !memcmp(b->bssid, W.bssid, 6) && W.state == 3 ? T_OK "  connected" T_TEXT : ""); }
    if (!nbss) printf(T_SUB "  no networks heard" T_TEXT "\n");
}
static Bss *sorted(int pos) {
    int i, j, idx[64];
    for (i = 0; i < nbss; i++) idx[i] = i;
    for (i = 0; i < nbss; i++) for (j = i + 1; j < nbss; j++) if (bss[idx[j]].rssi > bss[idx[i]].rssi) { int t = idx[i]; idx[i] = idx[j]; idx[j] = t; }
    return pos >= 1 && pos <= nbss ? &bss[idx[pos - 1]] : 0;
}
/* for Wren programs (netprobe.c): the networks heard, the strongest first, and asking again */
/* -1 the card is off or there is none, 0 not connected, 1 and 2 joining, 3 connected */
int wifi_link(char *name, int n, int *percent) { int p = 2 * (W.rssi + 100); *percent = p < 0 ? 0 : p > 100 ? 100 : p; snprintf(name, n, "%s", W.state ? W.ssid : ""); return W.up ? W.state : -1; }
int wifi_seen(int i, char *ssid, u8 *bssid, int *chan, int *rssi, const char **sec, int *ours, int *age) {
    Bss *b = sorted(i + 1); if (!b) return 0; memcpy(ssid, b->ssid, 33); ssid[32] = 0; memcpy(bssid, b->bssid, 6); *chan = b->chan; *rssi = b->rssi; *sec = sec_name(b); *ours = W.state == 3 && !memcmp(b->bssid, W.bssid, 6); *age = (int)((ticks_ms() - b->seen) / 1000); return 1;
}
int wifi_look(void) { if (!W.up) return 0; if (!job) begin(J_LOOK); return 1; }
/* the i-th network of the last search, strongest first; 0: no more. now: it is the one in use */
static Bss *sorted(int pos);
const char *wifi_heard(int i, int *percent, int *now) { Bss *b = sorted(i + 1); if (!b) return 0; *percent = b->rssi >= -50 ? 100 : b->rssi <= -100 ? 0 : 2 * (b->rssi + 100); *now = W.state == 3 && !memcmp(b->bssid, W.bssid, 6); return b->ssid_len ? b->ssid : ""; }
/* 1 on, 0 off, -1 there is no card for it */
int wifi_wanted(char *land, char *name) { static int looked = -1; if (looked < 0) looked = !sys.installer && !sys.safemode && (pci || find_card()); if (!looked) return -1; if (!W.up && looked == 1) cfg_load(); looked = 2; strcpy(land, country); sprintf(name, "%s", W.state == 3 ? W.ssid : ""); return S.auto_on; }
int c_wifi(int argc, char **argv) {
    const char *a = argc > 1 ? argv[1] : ""; char why_[120];
    if (!strcmp(a, "log")) {
        if (!wln) { char *t = read_file("/system/wifi.log", 0); if (t) { printf("%s", t); free(t); } else printf(T_SUB "no Wi-Fi log yet" T_TEXT "\n"); }
        else { con_write(wl, wln); log_save(); }
        printf(T_SUB "(saved as /system/wifi.log on the boot disk)" T_TEXT "\n"); return 0;
    }
    if (*a && strcmp(a, "status")) settle();
    if (!strcmp(a, "country")) {
        if (argc > 2 && strlen(argv[2]) == 2) { country[0] = toupper(argv[2][0]); country[1] = toupper(argv[2][1]); cfg_load(); country[0] = toupper(argv[2][0]); country[1] = toupper(argv[2][1]); cfg_save(); if (W.up) set_domain(); }
        printf("country rules: " T_HI "%s" T_TEXT "\n", country); return 0;
    }
    if (!strcmp(a, "standard")) {
        int i, k = -1; if (argc > 2) for (i = 0; i < 4; i++) if (!strcmp(argv[2], level_name[i])) k = i; if (argc > 2 && k < 0) { printf("usage: wifi standard [ax | ac | n | old]\n"); return 1; }
        cfg_load(); if (k >= 0) { std_want = std_now = k; cfg_save(); if (W.state == 3 && S.have) { disconnect(); join_saved(0); } } printf("newest standard to use: " T_HI "802.11%s" T_TEXT "\n", std_want ? level_name[std_want] : "n without block ack"); return 0; }
    if (!strcmp(a, "off")) { disconnect(); halt_dma(); W.up = 0; started = 1; cfg_load(); S.auto_on = 0; cfg_save(); printf("Wi-Fi off (until " T_HI "wifi on" T_TEXT ").\n"); return 0; }
    if (!strcmp(a, "forget")) { disconnect(); cfg_load(); memset(&S, 0, sizeof S); S.auto_on = 1; cfg_save(); printf("Saved network forgotten.\n"); return 0; }
    if (!strcmp(a, "on") || !strcmp(a, "scan") || !strcmp(a, "connect")) {
        if (!W.up) { printf(T_SUB "Starting the Wi-Fi card ..." T_TEXT "\n"); snprintf(cfg_state, sizeof cfg_state, "ok"); if (!start(0)) { printf(T_SUB "Details: " T_HI "wifi log" T_TEXT "\n"); return 1; } printf(T_OK "Wi-Fi card ready" T_TEXT " (firmware %s)\n", W.fwver); }
        cfg_load(); if (!S.auto_on) { S.auto_on = 1; cfg_save(); }
        if (!strcmp(a, "connect")) next_try = ticks_ms() + 180000;      /* no automatic joining (and new scan list) while questions are being answered */
        if (!strcmp(a, "on")) { if (S.have && W.state != 3) join_saved(0); return 0; }
        if (W.state != 3 || !strcmp(a, "scan")) { printf(T_SUB "Scanning ..." T_TEXT "\n"); nbss = 0; do_scan(6000, 0, 0); log_save(); }
        if (!strcmp(a, "scan")) { list_networks(); return 0; }
        {
            Bss *b = 0, *u[1]; char name[33] = "", pass[80], why[160]; u8 pmk[32]; int i, n = 0, hidden = 0, secured, ok;
            if (argc > 2) {
                for (i = 2; i < argc && n < 32; i++) n += snprintf(name + n, 33 - n, "%s%s", i > 2 ? " " : "", argv[i]);
                n = (int)strlen(name); b = pick(name, n); if (!b) b = pick_loose(name);
            } else {
                char *l; list_networks();
                l = read_line("Network number (h: a hidden network): "); if (!l || !*l) return 1;
                if (tolower((u8)l[0]) != 'h') { b = sorted(atoi(l)); if (!b) { printf(T_BAD "No such number." T_TEXT "\n"); return 1; } }
                if (!b || !b->ssid_len) {
                    b = 0; l = read_line("Its name, exactly as written (also capital letters): "); if (!l || !*l) return 1;
                    if (strlen(l) > 32) { printf(T_BAD "A network name has at most 32 characters." T_TEXT "\n"); return 1; }
                    strcpy(name, l); n = (int)strlen(name); b = pick(name, n);
                }
            }
            if (!b) {                                                  /* not announced: ask for it by name on every channel */
                if (W.state) disconnect();
                printf(T_SUB "Asking for the hidden network \"%s\" ..." T_TEXT "\n", name);
                nno = 0; do_scan(6000, name, n); log_save(); hidden = 1;
                b = pick(name, n);
                if (!b && !unnamed(u, 1, -1)) {
                    printf(T_BAD "No network called \"%s\" answered." T_TEXT " A hidden name must be typed exactly, also capital letters.\n", name); list_networks(); return 1;
                }
            }
            if (b && !joinable(b, why, sizeof why)) { printf(T_BAD "%s" T_TEXT "\n", why); return 1; }
            secured = b ? b->rsn != 0 : unnamed(u, 1, 1) > 0; memset(pmk, 0, 32);
            if (secured) {
                int k = ask_secret(b ? "Password (hidden, Esc cancels): " : "Password (hidden, empty: none, Esc cancels): ", pass, sizeof pass);
                if (k < 0) return 1;
                if (!b && !k) secured = 0;
                else if (k < 8 || k > 63) { printf(T_BAD "A WPA2 password has 8 to 63 characters." T_TEXT "\n"); return 1; }
                else { printf(T_SUB "Working out the key ..." T_TEXT "\n"); if (b) wpa_pmk(pass, (u8 *)b->ssid, b->ssid_len, pmk); else wpa_pmk(pass, (u8 *)name, n, pmk); }
                memset(pass, 0, sizeof pass);
            }
            if (W.state) disconnect();
            printf(T_SUB "Joining \"%s\" ..." T_TEXT "\n", b ? b->ssid : name);
            nno = 0; ok = b ? connect_to(b, pmk, why, sizeof why) : join_unnamed(name, n, pmk, secured, why, sizeof why);
            next_try = ticks_ms() + 15000;
            if (!ok) { printf(T_BAD "Could not join: %s" T_TEXT "\n" T_SUB "Details: " T_HI "wifi log" T_TEXT "\n", why); return 1; }
            memcpy(S.ssid, W.ssid, 33); S.ssid_len = W.ssid_len; memcpy(S.pmk, pmk, 32); S.have = 1; S.auto_on = 1; S.hidden = hidden; S.chan = W.chan; memcpy(S.ap, W.bssid, 6); cfg_save();
            printf(T_OK "Connected to \"%s\"." T_TEXT " It is saved and joined at every start. Getting an address ...\n", W.ssid);
        }
        return 0;
    }
    if (*a && strcmp(a, "status")) { printf("usage: wifi [scan | connect [name] | on | off | forget | log | country XX | standard ax]\n"); return 1; }
    cfg_load();
    if (!pci && !find_card()) printf(T_SUB "Wi-Fi card  " T_TEXT "none of the supported kind (MediaTek MT7921 or MT7902) found\n");
    else printf(T_SUB "Wi-Fi card  " T_TEXT "MediaTek %s (14c3:%04x)%s\n", card_name(), pci_dev_id, W.up ? "" : T_SUB "  - not started" T_TEXT);
    if (W.up) printf(T_SUB "firmware    " T_TEXT "%s\n" T_SUB "address     " T_TEXT "%02x:%02x:%02x:%02x:%02x:%02x\n", W.fwver, W.mac[0], W.mac[1], W.mac[2], W.mac[3], W.mac[4], W.mac[5]);
    else if (W.why[0]) printf(T_SUB "problem     " T_BAD "%s" T_TEXT "\n", W.why);
    if (W.state == 3) printf(T_SUB "network     " T_OK "%s" T_TEXT "  channel %d, %d dBm, %s%s, %d min, %u frames in / %u out\n", W.ssid, W.chan, W.rssi, W.secure ? "WPA2" : "open", W.he ? ", 802.11ax" : W.vht ? ", 802.11ac" : W.ht ? ", 802.11n" : "", (int)((ticks_ms() - W.connected_at) / 60000), W.rxn, W.txn), printf(T_SUB "speed       " T_TEXT "%s, at most %d MHz; in bundles: in %s, out %s; %u repeated, %u lost, %u without room\n", (speed(why_, sizeof why_), *why_ ? why_ : "not known yet"), 20 << W.width, rb[0].on ? "yes" : "no", tx_ba == 2 ? "yes" : "no", ba_old, ba_lost, pool_full);
    else printf(T_SUB "network     " T_TEXT "not connected\n");
    printf(T_SUB "saved       " T_TEXT "%s%s\n", S.have ? S.ssid : "none", !S.have ? "" : !S.auto_on ? "  (wifi off)" : S.hidden ? "  (hidden)" : "");
    printf(T_SUB "country     " T_TEXT "%s\n", country);
    printf(T_SUB "commands: wifi scan | wifi connect [name] | wifi on | wifi off | wifi forget | wifi log | wifi country XX | wifi standard" T_TEXT "\n");
    return 0;
}
