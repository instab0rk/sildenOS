/* Network adapters. Two kinds work:
 *   - adapters the firmware has a driver for (most built-in Ethernet ports)
 *   - USB: phones sharing their connection (RNDIS, NCM, ECM) and USB network adapters that speak ECM or NCM
 */
#include "net.h"
#define G_SNP   {0xA19832B9,0xAC25,0x11D3,{0x9A,0x2D,0x00,0x90,0x27,0x3F,0xC1,0x4D}}
#define G_USBIO {0x2B2F68D6,0x0CD2,0x44cf,{0x8E,0x8B,0xBB,0xA2,0x0B,0x1B,0x5B,0x75}}
#define G_PCIIO {0x4cf5b200,0x68b8,0x4ca5,{0x9e,0xec,0xb2,0x3e,0x3f,0x50,0x02,0x9a}}
#define G_WIFI2 {0x1b0fb9bf,0x699d,0x4fdd,{0xa7,0xc3,0x25,0x46,0x68,0x1b,0xf6,0x3b}}

/* ---- adapters driven by the firmware (Simple Network Protocol) ---- */
typedef struct { u32 State, HwAddrSize, HdrSize, MaxPacket, NvSize, NvAccess, FilterMask, FilterSetting, MaxMc, McCount; u8 Mc[16][32]; u8 Addr[32], Bcast[32], Perm[32]; u8 IfType, MacChangeable, MultiTx, MediaSup, Media; } SNPMODE;
typedef struct {
    u64 Rev; EFI_STATUS (*Start)(void *); void *Stop; EFI_STATUS (*Initialize)(void *, u64, u64); void *Reset, *Shutdown;
    EFI_STATUS (*Filters)(void *, u32 on, u32 off, u8 resetmc, u64 n, void *mc); void *StationAddress, *Statistics, *McIp, *NvData;
    EFI_STATUS (*GetStatus)(void *, u32 *irq, void **txbuf); EFI_STATUS (*Transmit)(void *, u64 hdr, u64 len, void *buf, void *src, void *dst, u16 *proto);
    EFI_STATUS (*Receive)(void *, u64 *hdr, u64 *len, void *buf, void *src, void *dst, u16 *proto); EFI_EVENT WaitForPacket; SNPMODE *Mode;
} SNP;
static SNP *snp; static EFI_HANDLE snp_h; static u8 *txpool; static u32 txbusy;
/* The card may be in a dock that is unplugged: the firmware takes its driver away then, from a timer of its own, between two of our lines. So sildenOS holds the card as a driver does (usbhid.c),
 * the firmware tells it beforehand, and it lets go: snp_gone(). Without that the firmware keeps half of a driver, for a device whose memory it has freed. While the card is spoken to, that timer waits */
int driver_take(EFI_HANDLE h, EFI_GUID *g, void **x, u32 how); void driver_leave(EFI_HANDLE h, EFI_GUID *g);
#define WITH_CARD(none) u64 tpl_ = BS->RaiseTPL(8); if (!snp || proto(snp_h, (EFI_GUID)G_SNP) != snp) { snp = 0; BS->RestoreTPL(tpl_); return none; }
#define DONE_CARD BS->RestoreTPL(tpl_);
void snp_gone(EFI_HANDLE h) { EFI_GUID g = G_SNP; if (!snp_h || h != snp_h) return; if (snp) klog("NET the firmware takes the network card away\n"); snp = 0; snp_h = 0; driver_leave(h, &g); }
static void snp_drop(void) { EFI_GUID g = G_SNP; EFI_HANDLE h = snp_h; u64 t = BS->RaiseTPL(8); snp = 0; snp_h = 0; if (h) driver_leave(h, &g); BS->RestoreTPL(t); }
static void snp_reclaim(void) { void *b; int i; for (i = 0; i < 16; i++) { b = 0; if (EFI_ERR(snp->GetStatus(snp, 0, &b)) || !b) break; if ((u8 *)b >= txpool && (u8 *)b < txpool + 16 * 2048) txbusy &= ~(1u << (((u8 *)b - txpool) / 2048)); } }
static int snp_send(Nic *n, const u8 *f, int len) {
    int i, t, ok = 0; u8 *b; WITH_CARD(0)
    for (t = 0; t < 50; t++) { snp_reclaim(); for (i = 0; i < 16; i++) if (!(txbusy >> i & 1)) goto got; BS->Stall(200); }
    txbusy = 0; i = 0;
got:
    b = txpool + i * 2048; memcpy(b, f, len);
    for (t = 0; t < 20 && !ok; t++) { EFI_STATUS s = snp->Transmit(snp, 0, len, b, 0, 0, 0); if (!EFI_ERR(s)) { txbusy |= 1u << i; ok = 1; } else { snp_reclaim(); BS->Stall(100); } }
    DONE_CARD return ok;
}
static int snp_recv(Nic *n, u8 *f, int cap) { u64 l = cap; EFI_STATUS s; WITH_CARD(0) s = snp->Receive(snp, 0, &l, f, 0, 0, 0); DONE_CARD return EFI_ERR(s) ? 0 : (int)l; }
static int snp_alive(Nic *n) { WITH_CARD(0) DONE_CARD return 1; }
static int snp_link(Nic *n) { u32 irq = 0; int r; WITH_CARD(0) snp->GetStatus(snp, &irq, 0); r = !snp->Mode->MediaSup || snp->Mode->Media; DONE_CARD return r; }
static int snp_open(EFI_HANDLE h, Nic *n) {
    EFI_GUID g = G_SNP; SNP *s = 0; int i;
    if (!proto(h, g)) return 0;
    /* take the adapter away from the firmware's own network stack, which would swallow our packets */
    snp_drop(); if (!driver_take(h, &g, (void **)&s, 0x30) || !s) s = proto(h, g); if (!s) return 0; snp_h = h;
    if (s->Mode->State == 0) s->Start(s);
    if ((s->Mode->State == 1 && EFI_ERR(s->Initialize(s, 0, 0)) && EFI_ERR(s->Initialize(s, 0, 0))) || s->Mode->State != 2 || s->Mode->HwAddrSize != 6) { snp_drop(); return 0; }
    s->Filters(s, (1 | 4 | 2) & s->Mode->FilterMask, 0, 0, 0, 0);
    if (!txpool) txpool = page_alloc(16 * 2048);
    snp = s; txbusy = 0; n->h = h; memcpy(n->mac, s->Mode->Addr, 6); strcpy(n->kind, "firmware driver"); strcpy(n->name, "Ethernet");
    for (i = 0; i < 64; i++) { u8 t[2048]; if (!snp_recv(n, t, 2048)) break; }
    n->send = snp_send; n->recv = snp_recv; n->alive = snp_alive; n->link = snp_link;
    return 1;
}

/* ---- USB ---- */
typedef struct { u8 Type, Req; u16 Value, Index, Len; } USBREQ;
typedef struct { u8 Len, Type; u16 Usb; u8 Class, Sub, Proto, Max0; u16 Vid, Pid, Rel; u8 iMan, iProd, iSer, nCfg; } USBDEV;
typedef struct { u8 Len, Type, Num, Alt, nEp, Class, Sub, Proto, iName; } USBIF;
typedef struct { u8 Len, Type, Addr, Attr, MaxLo, MaxHi, Interval; } USBEP;
typedef struct {
    EFI_STATUS (*Control)(void *, USBREQ *, int dir, u32 ms, void *data, u64 len, u32 *st);
    EFI_STATUS (*Bulk)(void *, u8 ep, void *data, u64 *len, u64 ms, u32 *st);
    void *AsyncInt, *SyncInt, *Iso, *AsyncIso;
    EFI_STATUS (*GetDev)(void *, USBDEV *); EFI_STATUS (*GetCfg)(void *, u8 *); EFI_STATUS (*GetIf)(void *, USBIF *); EFI_STATUS (*GetEp)(void *, u8 i, USBEP *);
    EFI_STATUS (*GetStr)(void *, u16 lang, u8 id, u16 **s); void *Langs, *PortReset;
} USBIO;
enum { M_RNDIS = 1, M_ECM, M_NCM };
static USBIO *uc, *ud; static EFI_HANDLE udh; static int umode, uin, uout, umax, uif; static u8 *ubuf, *utx; static int upos, uend, undp, uidx; static u16 useq;
#define UBUF 16384

static int ctl(USBIO *u, int type, int req, int val, int idx, void *d, int len) {
    USBREQ r; u32 st = 0; r.Type = type; r.Req = req; r.Value = val; r.Index = idx; r.Len = len;
    return !EFI_ERR(u->Control(u, &r, !len ? 2 : type & 0x80 ? 0 : 1, 1000, d, len, &st));
}
static int bulk(USBIO *u, int ep, void *d, int len, int ms) { u64 l = len; u32 st = 0; EFI_STATUS s = u->Bulk(u, ep, d, &l, ms, &st); if (EFI_ERR(s) && !(ep & 0x80)) return 0; return EFI_ERR(s) && !l ? 0 : EFI_ERR(s) && (ep & 0x80) && l == (u64)len ? 0 : (int)l; }

/* RNDIS: control messages travel as "encapsulated commands" */
static u32 rid;
static int rndis(u32 *m, int len, u32 *ans, int cap) {
    int i; m[1] = len; m[2] = ++rid;
    if (!ctl(uc, 0x21, 0, 0, uif, m, len)) return 0;
    for (i = 0; i < 40; i++) { memset(ans, 0, cap); if (ctl(uc, 0xA1, 1, 0, uif, ans, cap) && ans[0] == (m[0] | 0x80000000u) && ans[2] == rid) return ans[3] == 0; BS->Stall(5000); }
    return 0;
}
static int rndis_init(Nic *n) {
    u32 m[32], a[64]; memset(m, 0, sizeof m);
    m[0] = 2; m[3] = 1; m[4] = 0; m[5] = UBUF; if (!rndis(m, 24, a, 52)) return 0;                 /* ask for exactly the size of each answer: firmware USB drivers dislike short replies */
    memset(m, 0, sizeof m); m[0] = 4; m[3] = 0x01010101; m[4] = 48; m[5] = 20; if (!rndis(m, 28 + 48, a, 30) || a[4] < 6) return 0;
    memcpy(n->mac, (u8 *)a + 8 + a[5], 6);
    memset(m, 0, sizeof m); m[0] = 5; m[3] = 0x0001010E; m[4] = 4; m[5] = 20; m[7] = 1 | 4 | 8; return rndis(m, 32, a, 16);
}
static int usb_send(Nic *n, const u8 *f, int len) {
    int h = 0, t;
    if (umode == M_RNDIS) { u32 *p = (u32 *)utx; memset(p, 0, 44); p[0] = 1; p[1] = 44 + len; p[2] = 36; p[3] = len; h = 44; }
    else if (umode == M_NCM) {                                   /* header, one pointer table, one frame */
        u16 *w = (u16 *)utx; memset(utx, 0, 32); memcpy(utx, "NCMH", 4); w[2] = 12; w[3] = useq++; w[4] = 32 + len; w[5] = 12; memcpy(utx + 12, "NCM0", 4); w[8] = 16; w[10] = 32; w[11] = len; h = 32;
    }
    memcpy(utx + h, f, len); t = h + len;
    if (t % umax == 0 && umode == M_RNDIS) { memset(utx + t, 0, 4); t += 4; ((u32 *)utx)[1] += 4; }      /* part of the message, or the other side takes it for the start of the next one */
    else if (t % umax == 0) { utx[t++] = 0; if (umode == M_NCM) ((u16 *)utx)[4]++; }         /* a full last packet would not end the transfer */
    return bulk(ud, uout, utx, t, 500) > 0;
}
static int usb_recv(Nic *n, u8 *f, int cap) {
    int len, off;
    for (;;) {
        if (upos >= uend) {
            uend = bulk(ud, uin, ubuf, UBUF, 1); upos = 0; if (uend <= 0) { uend = 0; return 0; }
            if (umode == M_NCM) { u16 *w = (u16 *)ubuf; if (uend < 28 || memcmp(ubuf, "NCMH", 4)) { uend = 0; return 0; } undp = w[5]; uidx = 0; }
        }
        if (umode == M_ECM) { len = uend; off = 0; upos = uend; }
        else if (umode == M_RNDIS) {
            u32 *p = (u32 *)(ubuf + upos); if (uend - upos < 44) { upos = uend; continue; }
            if (p[1] < 8 || p[1] > (u32)(uend - upos)) { upos = uend; continue; }
            off = upos + 8 + p[2]; len = p[3]; upos += p[1]; if (p[0] != 1) continue;
        } else {
            u16 *d; if (!undp || undp + 16 > uend || memcmp(ubuf + undp, "NCM", 3)) { upos = uend; continue; }
            d = (u16 *)(ubuf + undp); if (8 + uidx * 4 + 4 > d[2] || undp + d[2] > uend || !d[4 + uidx * 2] || !d[5 + uidx * 2]) { undp = d[3] > undp ? d[3] : 0; uidx = 0; if (!undp) upos = uend; continue; }          /* tables may only point forward, or a bad packet could loop forever */
            off = d[4 + uidx * 2]; len = d[5 + uidx * 2]; uidx++;
        }
        if (len < 14 || len > cap || off < 0 || off + len > uend) continue;
        memcpy(f, ubuf + off, len); return len;
    }
}
static int usb_alive(Nic *n) { return proto(udh, (EFI_GUID)G_USBIO) == ud; }
static int usb_link(Nic *n) { return 1; }

static int same_device(EFI_HANDLE a, EFI_HANDLE b) {              /* device paths equal except the interface number at the end */
    u8 *p = proto(a, (EFI_GUID)G_DP), *q = proto(b, (EFI_GUID)G_DP); int i = 0;
    if (!p || !q) return 0;
    for (;; i += *(u16 *)(p + i + 2)) {
        int l = *(u16 *)(p + i + 2), last = p[i + l] == 0x7f;
        if (l < 4 || p[i] == 0x7f || l != *(u16 *)(q + i + 2)) return 0;
        if (last) return p[i] == 3 && p[i + 1] == 5 && q[i] == 3 && q[i + 1] == 5 && p[i + 4] == q[i + 4] && q[i + l] == 0x7f;
        if (memcmp(p + i, q + i, l)) return 0;
    }
}
static int usb_kind(USBIF *f) {
    if ((f->Class == 0xE0 && f->Sub == 1 && f->Proto == 3) || (f->Class == 2 && f->Sub == 2 && f->Proto == 0xFF) || (f->Class == 0xEF && f->Sub == 4)) return M_RNDIS;
    if (f->Class == 2 && f->Sub == 6) return M_ECM;
    if (f->Class == 2 && f->Sub == 13) return M_NCM;
    return 0;
}
static u8 *raw_cfg(USBIO *u, int i, int *len) {
    u8 h[9], *c; if (!ctl(u, 0x80, 6, 0x200 | i, 0, h, 9)) return 0;
    *len = h[2] | h[3] << 8; if (*len < 9 || *len > 4096) return 0; c = malloc(*len);
    if (!ctl(u, 0x80, 6, 0x200 | i, 0, c, *len)) { free(c); return 0; } return c;
}
int btusb_holds(int vid, int pid); static void usb_str(USBIO *u, int id, char *o, int n) { u16 *s = 0; int i; o[0] = 0; if (!id || EFI_ERR(u->GetStr(u, 0x409, id, &s)) || !s) return; for (i = 0; s[i] && i < n - 1; i++) o[i] = s[i] < 127 && s[i] > 31 ? (char)s[i] : '?'; o[i] = 0; BS->FreePool(s); }
static int hexv(int c) { return isdigit(c) ? c - '0' : (c | 32) - 'a' + 10; }

static int usb_open(EFI_HANDLE *h, int cnt, int ci, Nic *n) {
    USBIO *c = proto(h[ci], (EFI_GUID)G_USBIO), *d = 0; USBIF cf, df; USBDEV dv; int kind, i, j, len, macstr = 0; u8 *raw, act[9]; char s[64], m[32];
    if (EFI_ERR(c->GetIf(c, &cf)) || !(kind = usb_kind(&cf)) || EFI_ERR(c->GetDev(c, &dv))) return 0;
    for (i = 0; i < cnt; i++) {
        USBIO *u; USBIF f; if (i == ci || !same_device(h[ci], h[i]) || !(u = proto(h[i], (EFI_GUID)G_USBIO)) || EFI_ERR(u->GetIf(u, &f)) || f.Class != 0x0A) continue;
        if (!d || f.Num == cf.Num + 1) d = u, df = f, udh = h[i];
    }
    if (!d) return 0;
    uc = c; ud = d; uif = cf.Num; umode = kind; upos = uend = 0; useq = 0;
    if (!ubuf) ubuf = page_alloc(UBUF + 4096), utx = page_alloc(4096);
    if (kind == M_NCM) { u32 p[8]; memset(p, 0, sizeof p); if (ctl(c, 0xA1, 0x80, 0, cf.Num, p, 28) && p[1] > UBUF) { u32 z = UBUF; ctl(c, 0x21, 0x86, 0, cf.Num, &z, 4); } }
    if (kind != M_RNDIS || !df.nEp) { ctl(d, 0x01, 11, 1, df.Num, 0, 0); d->GetIf(d, &df); }           /* alternate setting 1 carries the data */
    uin = uout = 0; umax = 512;
    for (i = 0; i < df.nEp; i++) { USBEP e; if (EFI_ERR(d->GetEp(d, i, &e)) || (e.Attr & 3) != 2) continue; if (e.Addr & 0x80) uin = e.Addr; else uout = e.Addr, umax = e.MaxLo | (e.MaxHi & 7) << 8; }
    if (!uin || !uout || !umax) return 0;
    if (kind == M_RNDIS) { if (!rndis_init(n)) return 0; }
    else {
        raw = 0; if (!EFI_ERR(c->GetCfg(c, act))) for (j = 0; j < dv.nCfg; j++) { free(raw); if ((raw = raw_cfg(c, j, &len)) && raw[5] == act[5]) break; }
        if (raw) { for (i = 0, j = -1; i + 2 < len && raw[i]; i += raw[i]) { if (raw[i + 1] == 4) j = raw[i + 2]; if (raw[i + 1] == 0x24 && raw[i + 2] == 0x0F && j == cf.Num) macstr = raw[i + 3]; } free(raw); }
        usb_str(c, macstr, m, 32);
        if (strlen(m) == 12) for (i = 0; i < 6; i++) n->mac[i] = hexv(m[i * 2]) << 4 | hexv(m[i * 2 + 1]); else { random_bytes(n->mac, 6); n->mac[0] = 2; }
        ctl(c, 0x21, 0x43, 4 | 8 | 2, cf.Num, 0, 0);
    }
    n->h = h[ci]; usb_str(c, dv.iMan, s, 24); usb_str(c, dv.iProd, n->name, 38); if (s[0] && strncmp(n->name, s, strlen(s))) { char t[64]; snprintf(t, 64, "%s %s", s, n->name); strcpy(n->name, t); }
    if (!n->name[0]) strcpy(n->name, "USB network device");
    snprintf(n->kind, 24, "USB %s", kind == M_RNDIS ? "RNDIS" : kind == M_ECM ? "ECM" : "NCM");
    n->send = usb_send; n->recv = usb_recv; n->alive = usb_alive; n->link = usb_link;
    return 1;
}
/* Adapters with a maker-specific main mode often have a standard mode as their second configuration. */
static int usb_switch(EFI_HANDLE h) {
    USBIO *u = proto(h, (EFI_GUID)G_USBIO); USBDEV d; u8 act[9], *c; int i, j, len; USBIF f;
    if (!u || EFI_ERR(u->GetDev(u, &d)) || d.nCfg < 2 || EFI_ERR(u->GetIf(u, &f)) || f.Num || f.Class != 0xFF || EFI_ERR(u->GetCfg(u, act))) return 0;
    for (i = 0; i < d.nCfg; i++) {
        if (!(c = raw_cfg(u, i, &len))) continue;
        for (j = 0; j + 8 < len && c[j]; j += c[j]) if (c[j + 1] == 4 && c[j + 5] == 2 && (c[j + 6] == 6 || c[j + 6] == 13) && c[5] != act[5]) { int v = c[5]; free(c); return ctl(u, 0, 9, v, 0, 0, 0); }
        free(c);
    }
    return 0;
}

/* ---- finding hardware ---- */
static u32 pci_id(EFI_HANDLE h, u32 *cls) {
    struct { void *a[8 + 2]; EFI_STATUS (*Read)(void *, int, u32, u64, void *); } *p = proto(h, (EFI_GUID)G_PCIIO); u32 id = 0;
    /* PollMem, PollIo, Mem.Read, Mem.Write, Io.Read, Io.Write, then Pci.Read */
    EFI_STATUS (*rd)(void *, int, u32, u64, void *);
    if (!p) return 0;
    rd = (void *)((void **)p)[6];
    if (EFI_ERR(rd(p, 2, 0, 1, &id)) || EFI_ERR(rd(p, 2, 8, 1, cls))) return 0;
    return id;
}
void nic_connect(void) {
    EFI_GUID g = G_PCIIO; EFI_HANDLE *h; u64 n = 0, i; u32 c;
    if (EFI_ERR(BS->LocateHandleBuffer(2, &g, 0, &n, &h))) return;
    for (i = 0; i < n; i++) if (pci_id(h[i], &c) && (c >> 24 == 2 || c >> 16 == 0x0C03)) BS->ConnectController(h[i], 0, 0, 1);
    BS->FreePool(h);
}
/* A PC that starts fast leaves its USB ports asleep when nothing on them is needed for that (the Yoga 6 does): then the firmware knows no USB device at all, not
 * even the ones inside. This lets it start its drivers for them. The answer is how many controllers there are; *ms is how long it took */
int usb_wake(int *ms) {
    EFI_GUID g = G_PCIIO; EFI_HANDLE *h; u64 n = 0, i, t = ticks_ms(); u32 c; int k = 0; if (EFI_ERR(BS->LocateHandleBuffer(2, &g, 0, &n, &h))) return 0;
    for (i = 0; i < n; i++) if (pci_id(h[i], &c) && c >> 16 == 0x0C03 && (c >> 8 & 0xff) <= 0x30) {
#ifdef USB_ASLEEP                                                              /* for a test: as such a PC would */
        BS->DisconnectController(h[i], 0, 0); { EFI_GUID gu = G_USBIO; u64 m = 0; EFI_HANDLE *x = 0; if (!EFI_ERR(BS->LocateHandleBuffer(2, &gu, 0, &m, &x))) BS->FreePool(x); klog("usb: asleep, %d devices\n", (int)m); }
#endif
        k++; BS->ConnectController(h[i], 0, 0, 1); }
    BS->FreePool(h); *ms = (int)(ticks_ms() - t); return k;
}
static Nic one;
#ifdef NET_TESTWIFI                                                 /* tests/vm/twonets.py: the first network card plays the Wi-Fi, connected 12 s after the start */
#define FIRST 1
static Nic *wifi_nic_(void) { static Nic w; static SNP *mine; EFI_GUID g = G_SNP; EFI_HANDLE *h; u64 n = 0; if (!mine && !EFI_ERR(BS->LocateHandleBuffer(2, &g, 0, &n, &h))) { if (n > 1 && snp_open(h[0], &w)) mine = snp, snp = 0, snp_h = 0; BS->FreePool(h); strcpy(w.kind, "MT7921 driver"); strcpy(w.name, "Wi-Fi test"); } if (!mine || ticks_ms() < 12000) return 0; if (snp != mine) snp = mine, snp_h = w.h, txbusy = 0; return &w; }
#define wifi_nic wifi_nic_
#else
#define FIRST 0
#endif
#ifdef NET_TESTPULL                                                 /* tests/vm/netpull.py: 6 s after the start the card is taken away as the firmware does it when a dock is unplugged, 8 s later it is back, and so on */
static void pull(EFI_EVENT e, void *ctx) {
    static int k; EFI_GUID g = G_PCIIO, gs = G_SNP; EFI_HANDLE *h; u64 n = 0, i, m = 0; u32 c; EFI_STATUS r = 0; if (!ctx || EFI_ERR(BS->LocateHandleBuffer(2, &g, 0, &n, &h))) return;
    for (i = 0; i < n; i++) if (pci_id(h[i], &c) && c >> 24 == 2) r = k & 1 ? BS->ConnectController(h[i], 0, 0, 1) : BS->DisconnectController(h[i], 0, 0); BS->FreePool(h); h = 0; if (!EFI_ERR(BS->LocateHandleBuffer(2, &gs, 0, &m, &h))) BS->FreePool(h);
    klog("PULL %s: %x, %d left\n", k++ & 1 ? "back" : "out", (unsigned)r & 0xff, (int)m);
}
#endif
/* the Wi-Fi card in place of the adapter in use; 0: it is not connected */
Nic *nic_wifi(void) { Nic *w = wifi_nic(); if (!w) return 0; one = *w; return &one; }
/* once, into the log: which network cards are in the PC, and whether the firmware drives them */
static void nic_note(void) {
    static int done; EFI_GUID g = G_PCIIO, gs = G_SNP; EFI_HANDLE *h; u64 n = 0, i; u32 c, id; if (done++ || EFI_ERR(BS->LocateHandleBuffer(2, &g, 0, &n, &h))) return;
    for (i = 0; i < n; i++) if ((id = pci_id(h[i], &c)) && c >> 24 == 2) { klog("NET card %04x:%04x, revision %02x, kind %02x\n", id & 0xffff, id >> 16, c & 255, c >> 16 & 255); } BS->FreePool(h); h = 0; n = 0;
    if (!EFI_ERR(BS->LocateHandleBuffer(2, &gs, 0, &n, &h)) && n) { for (i = 0; i < n; i++) { SNP *s = proto(h[i], gs); if (s && s->Mode) klog("NET the firmware drives one: %02x:%02x:%02x:..., state %u, says whether a cable is in: %s, cable: %s\n", s->Mode->Addr[0], s->Mode->Addr[1], s->Mode->Addr[2], s->Mode->State, s->Mode->MediaSup ? "yes" : "no", s->Mode->Media ? "yes" : "no"); } BS->FreePool(h); } else klog("NET the firmware drives no network card (its network stack may be switched off in the setup)\n");
}
Nic *nic_find(void) {
    EFI_GUID gu = G_USBIO, gs = G_SNP; EFI_HANDLE *h; u64 n = 0; int i, again;
#ifdef NET_TESTPULL
    { static EFI_EVENT ev; if (!ev) { BS->CreateEvent(0x80000200, 8, pull, &one, &ev); BS->SetTimer(ev, 1, 80000000); } }
#endif
#ifdef NET_TESTWIFI
    wifi_nic();
#endif
    nic_note(); { int device_off(const char *); if (device_off("cable")) { snp_drop(); return nic_wifi(); } }
    { Nic *rtl_nic(int *wait), *r; int wait; static u64 since; if (lan_wanted()) ; else if ((r = rtl_nic(&wait))) { one = *r; return &one; } else if (wait && (!since || ticks_ms() - since < 5000)) { if (!since) since = ticks_ms(); return 0; } }      /* rtl.c: the port on the board. A few seconds until the cable is ready */
    for (again = 0; again < 2; again++) {
        if (!EFI_ERR(BS->LocateHandleBuffer(2, &gu, 0, &n, &h))) {
            for (i = 0; i < (int)n; i++) { memset(&one, 0, sizeof one); if (usb_open(h, (int)n, i, &one)) { BS->FreePool(h); return &one; } }
            for (i = 0; i < (int)n; i++) if (usb_switch(h[i])) break;
            BS->FreePool(h); if (i < (int)n) { BS->Stall(200000); continue; }
        }
        break;
    }
    if (!EFI_ERR(BS->LocateHandleBuffer(2, &gs, 0, &n, &h))) {
        int pass; for (pass = 0; pass < (wifi_nic() ? 1 : 2); pass++) for (i = FIRST; i < (int)n; i++) { memset(&one, 0, sizeof one); if (snp_open(h[i], &one) && (pass || snp_link(&one))) { BS->FreePool(h); return &one; } }
        BS->FreePool(h); snp_drop();
    }
    return nic_wifi();
}
void nic_report(void) {
    EFI_GUID g = G_PCIIO, gu = G_USBIO, gw = G_WIFI2; EFI_HANDLE *h; u64 n = 0, i; u32 c, id; int k = 0;
    if (!EFI_ERR(BS->LocateHandleBuffer(2, &g, 0, &n, &h))) { for (i = 0; i < n; i++) if ((id = pci_id(h[i], &c)) && c >> 24 == 2) {
        int v = id & 0xffff, wifi = (c >> 16 & 255) == 0x80; const char *m = v == 0x14c3 ? "MediaTek" : v == 0x10ec ? "Realtek" : v == 0x8086 ? "Intel" : v == 0x168c || v == 0x17cb ? "Qualcomm" : v == 0x14e4 ? "Broadcom" : v == 0x1af4 ? "virtio" : "maker";
        printf(T_SUB "  built in  " T_TEXT "%s %04x:%04x  %s\n", m, v, id >> 16, wifi ? (v == 0x14c3 && (id >> 16 == 0x7961 || id >> 16 == 0x0608 || id >> 16 == 0x7902) ? "Wi-Fi card " T_OK "(supported: type wifi)" T_TEXT : "Wi-Fi card " T_GW "(sildenOS has no driver for this one)" T_TEXT) : proto(h[i], (EFI_GUID)G_SNP) ? "network port" : "network port"); k++; } BS->FreePool(h); }
    if (!EFI_ERR(BS->LocateHandleBuffer(2, &gw, 0, &n, &h))) { printf(T_SUB "  firmware  " T_TEXT "this firmware has its own Wi-Fi support (not used yet)\n"); BS->FreePool(h); }
    if (!EFI_ERR(BS->LocateHandleBuffer(2, &gu, 0, &n, &h))) { for (i = 0; i < n; i++) { USBIO *u = proto(h[i], gu); USBDEV d; USBIF f; char s[40]; if (EFI_ERR(u->GetDev(u, &d)) || EFI_ERR(u->GetIf(u, &f))) continue; s[0] = 0; if (!btusb_holds(d.Vid, d.Pid)) usb_str(u, d.iProd, s, 40);
        printf(T_SUB "  USB       " T_TEXT "%04x:%04x interface %d class %02x/%02x/%02x  %s%s\n", d.Vid, d.Pid, f.Num, f.Class, f.Sub, f.Proto, s, usb_kind(&f) ? T_OK "  network" T_TEXT : ""); } BS->FreePool(h); }
    if (!k) printf(T_SUB "  no built-in network card" T_TEXT "\n");
}
