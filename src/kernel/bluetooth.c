/* Bluetooth keyboards, mice and headphones, the older kind (BR/EDR) and Low Energy. From below: commands and events for the chip (HCI: Bluetooth Core 5.4, volume 4, part E), channels (L2CAP: volume 3, part A),
 * then for the older kind the description of the device (SDP: volume 3, part B) and its reports (HID profile 1.1.1), for the newer one pairing (SMP: volume 3, part H; the sums are in btcrypt.c) and
 * reports as values that change (ATT and GATT: volume 3, parts F and G; HID over GATT 1.0). Sound: AVDTP 1.3 and A2DP 1.3, made by sbc.c. btusb.c brings the packets, usbhid.c makes keys and movements of the reports.
 * The microphone of a headset, for calls (HFP), is in bthands.h and btvoice.h.
 * Nothing that is not paired gets in, and nothing is read as a key before the line is encrypted: a stranger nearby could type otherwise (CVE-2023-45866).
 * What is paired stands in /system/bluetooth.cfg, with its key; the chip is only started when something is paired, or for "bluetooth add". Test: tests/vm/bluetooth.py */
#include "kernel.h"
#include "fiber.h"
void random_bytes(void *p, int n); static void tell_number(void);
int btusb_open(char *say, int n, int *busy), btusb_listen(int on), btusb_command(const u8 *p, int n), btusb_data(const u8 *p, int n), btusb_ready(void (*step)(int)), btusb_lost(void), btusb_deaf(void); void btusb_poll(void), btusb_name(char *o, int n), btusb_close(void); extern char btusb_why[]; int btusb_voice(int wide, int again), btusb_voiced(char *o, int n), btusb_voice_there(void); void btusb_voice_off(void), btusb_ways(char *o, int n);
void bt_c1(const u8 *k, const u8 *r, const u8 *preq, const u8 *pres, int iat, const u8 *ia, int rat, const u8 *ra, u8 *out), bt_s1(const u8 *k, const u8 *r1, const u8 *r2, u8 *out), bt_f4(const u8 *u, const u8 *v, const u8 *x, int z, u8 *out), bt_f5(const u8 *w, const u8 *n1, const u8 *n2, const u8 *a1, const u8 *a2, u8 *mac, u8 *ltk), bt_f6(const u8 *w, const u8 *n1, const u8 *n2, const u8 *r, const u8 *io, const u8 *a1, const u8 *a2, u8 *out);
u32 bt_g2(const u8 *u, const u8 *v, const u8 *x, const u8 *y); int bt_mine(const u8 *irk, const u8 *a), bt_public(const u8 *d, u8 *pub), bt_shared(const u8 *d, const u8 *pub, u8 *out);
int air_open(const u8 *map, int len, const char *name); void air_report(int i, int id, const u8 *r, int n), air_close(int i); int air_kind(int i); u32 air_count(int i); extern int kbd_caps;
static int r16(const u8 *p) { return p[0] | p[1] << 8; } static void w16(u8 *p, int v) { p[0] = (u8)v; p[1] = (u8)(v >> 8); }

/* ---- what is paired. le: 0 the older kind, 1 Low Energy with a fixed address, 2 with one of its own making ---- */
enum { LEFT = 0x10000, BONDS = 8, CONS = 5, CHS = 9, MAPS = 1024, REPS = 16 };
typedef struct { int have, le, snd, mic; u8 addr[6], key[16], rnd[8], irk[16]; int ktype, ediv, id; char name[40]; int off; u8 map[MAPS]; int nmap; struct { int handle, id; } rep[REPS]; int nrep, led, ledid; u64 not_before; } Bond;
typedef struct { int st, psm, lcid, rcid, id, cin, cout, asked, mtu, mine; } Ch;      /* psm: with LEFT it was given up. st: 1 asked for, 2 being agreed on, 3 open; 4 they ask, and wait for the encryption. mine: we have asked for it */
typedef struct { int on, h, le; u8 addr[6]; int at; Bond *b; int enc, hid, ready, interval; Ch ch[CHS]; u8 in[1100]; int need, got; u32 keys_then; int asig, amed, actl; int cut, mine, res, pend; u64 since; } Con;      /* headphones: what is agreed on, the sound, and the buttons and the volume. cut: why it ended, mine: we wanted that; res: why the last channel was refused, pend: they told us to wait for one */
static Bond bond[BONDS]; static Con con[CONS]; static int on_ = 1, up, job, quit_, starting, percent; static char why[200], seen_[2400], state_[16]; static u8 me[6]; static u64 next_try; static int chip_, early_, found_;      /* chip_: 1 this PC has a chip that works, 0 none is known, -1 not known, as Bluetooth was in use before this was written down */
static void hexs(const u8 *p, int n, char *o) { int i; for (i = 0; i < n; i++) sprintf(o + 2 * i, "%02x", p[i]); o[2 * n] = 0; }
static int unhex(const char *h, u8 *o, int max) { int n = 0; while (h && h[0] > 32 && h[1] > 32 && n < max) { char t[3] = { h[0], h[1], 0 }; o[n++] = (u8)strtoul(t, 0, 16); h += 2; } return n; }
static void save(void) {
    char *o = malloc(BONDS * 3200 + 100), *p = o; int i, k; if (sys.readonly || !o) { free(o); return; } p += sprintf(p, "state=%s\n", state_[0] ? state_ : on_ ? "ok" : "off"); if (chip_ > 0) p += sprintf(p, "chip=1\n"); else if (!chip_) p += sprintf(p, "chip=0\n");
    for (i = 0; i < BONDS; i++) { Bond *b = &bond[i]; if (!b->have) continue; p += sprintf(p, "device=%d ", b->le); hexs(b->addr, 6, p); p += 12; *p++ = ' '; hexs(b->key, 16, p); p += 32; *p++ = ' '; hexs(b->rnd, 8, p); p += 16; p += sprintf(p, " %d %d %d ", b->ediv, b->ktype, b->id); hexs(b->irk, 16, p); p += 32; p += sprintf(p, " %d %d %d", b->led, b->ledid, b->nrep); for (k = 0; k < b->nrep; k++) p += sprintf(p, " %d %d", b->rep[k].handle, b->rep[k].id); p += sprintf(p, "\nname=%s\nmap=", b->name); hexs(b->map, b->nmap, p); p += b->nmap * 2; *p++ = '\n'; if (b->snd) p += sprintf(p, "sound=1\n"); if (b->mic) p += sprintf(p, "mic=1\n"); if (b->off) p += sprintf(p, "off=1\n"); }
    *p = 0; write_note("/system/bluetooth.cfg", o); free(o);
}
static int num(char **p) { while (**p == ' ') (*p)++; { int v = atoi(*p); while (**p > ' ') (*p)++; return v; } }
static int hexf(char **p, u8 *o, int n) { while (**p == ' ') (*p)++; { int k = unhex(*p, o, n); while (**p > ' ') (*p)++; return k; } }
static void load(void) {
    char *t = read_file("/system/bluetooth.cfg", 0), *p = t, *e; Bond *b = 0; int n = 0, k; memset(bond, 0, sizeof bond); on_ = 1; state_[0] = 0; chip_ = t ? -1 : 0; if (!t) return;
    for (; *p; p = e) { e = strchr(p, '\n'); if (e) *e++ = 0; else e = p + strlen(p);
        if (!strncmp(p, "state=", 6)) { on_ = strcmp(p + 6, "off") != 0; if (!strcmp(p + 6, "trying")) strcpy(state_, "trying"); }
        else if (!strncmp(p, "chip=", 5)) chip_ = atoi(p + 5);
        else if (!strncmp(p, "device=", 7) && n < BONDS) { b = &bond[n]; p += 7; b->le = num(&p); if (hexf(&p, b->addr, 6) != 6 || hexf(&p, b->key, 16) != 16) { memset(b, 0, sizeof *b); b = 0; continue; } n++; b->have = 1; hexf(&p, b->rnd, 8); b->ediv = num(&p); b->ktype = num(&p); b->id = num(&p); hexf(&p, b->irk, 16); b->led = num(&p); b->ledid = num(&p); b->nrep = num(&p); if (b->nrep < 0 || b->nrep > REPS) b->nrep = 0; for (k = 0; k < b->nrep; k++) b->rep[k].handle = num(&p), b->rep[k].id = num(&p); }
        else if (b && !strncmp(p, "name=", 5)) snprintf(b->name, 40, "%s", p + 5); else if (b && !strncmp(p, "sound=", 6)) b->snd = atoi(p + 6); else if (b && !strncmp(p, "mic=", 4)) b->mic = atoi(p + 4) != 0; else if (b && !strncmp(p, "off=", 4)) b->off = atoi(p + 4); else if (b && !strncmp(p, "map=", 4)) b->nmap = unhex(p + 4, b->map, MAPS); }
    free(t);
}
static int bonds(void) { int i, n = 0; for (i = 0; i < BONDS; i++) n += bond[i].have; return n; }
static Con *of(int h) { int i; for (i = 0; i < CONS; i++) if (con[i].on && con[i].h == h) return &con[i]; return 0; }

/* ---- the queues. What comes in is put away at once (bt_heard is called out of turn) and looked at in pump(); only reports go through directly, for a pointer must not wait ---- */
enum { QIN = 48, QOUT = 24 }; static struct { int acl, n; u8 d[1100]; } qi[QIN]; static volatile int qi_w, qi_r; static u32 lost_, din_, dout_, ddone_, dbad_; static u64 done_at; static u8 pb[2][1100]; static int pn[2];
static struct { int n; u8 d[260]; } qc[QOUT]; static int qc_w, qc_r; static struct { int n, le; u8 d[1100]; } qa[QOUT]; static int qa_w, qa_r; static volatile int credit = 1, room, leroom; static int len_, lelen, shared_;
static u64 cmd_at; static int want_op; static volatile int got_op; static u8 ret[260]; static int nret;
static int is_voice(int handle);
static int fast(Con *c, const u8 *p, int n) {                             /* p: one whole frame. 1: it was a report */
    int cid = r16(p + 2), i; if (!c || !c->ready || !c->enc || c->hid < 0) return 0; p += 4; n -= 4;
    if (c->le) { if (cid != 4 || n < 4 || p[0] != 0x1B || !c->b) return 0; for (i = 0; i < c->b->nrep; i++) if (c->b->rep[i].handle == r16(p + 1)) { air_report(c->hid, c->b->rep[i].id, p + 3, n - 3); return 1; } return 0; }
    for (i = 0; i < CHS; i++) if (c->ch[i].st == 3 && c->ch[i].lcid == cid && c->ch[i].psm == 0x13) { if (n < 2 || p[0] != 0xA1) return 0; if (c->keys_then) air_report(c->hid, p[1], p + 2, n - 2); else air_report(c->hid, 0, p + 1, n - 1); return 1; } return 0;
}
void bt_heard(int acl, const u8 *p, int n) {
    while (n > 0) { int k, need; u8 *b = pb[acl]; int *m = &pn[acl], head = acl ? 4 : 2; k = *m < head ? head - *m : 0; if (!k) { need = head + (acl ? r16(b + 2) : b[1]); if (need > 1100) { *m = 0; lost_++; return; } k = need - *m; } if (k > n) k = n; memcpy(b + *m, p, k); *m += k; p += k; n -= k;
        if (*m < head) continue; need = head + (acl ? r16(b + 2) : b[1]); if (need > 1100) { *m = 0; lost_++; return; } if (*m < need) continue; *m = 0;
        if (!acl && b[0] == 0x13) { int i; for (i = 0; i < b[2] && 5 + i * 4 < need + 1; i++) { Con *c = of(r16(b + 3 + i * 4) & 0xfff); int v = r16(b + 5 + i * 4); if (!c && is_voice(r16(b + 3 + i * 4) & 0xfff)) continue; ddone_ += v; if (!done_at) done_at = ticks_ms(); if (c && c->le && !shared_) leroom += v; else room += v; } continue; } if (acl) din_++;
        if (acl && (r16(b) >> 12 & 3) != 1 && need >= 8 && r16(b + 4) + 8 == need && fast(of(r16(b) & 0xfff), b + 4, need - 4)) continue;
        if ((qi_w + 1) % QIN == qi_r) { lost_++; continue; } qi[qi_w].acl = acl; qi[qi_w].n = need; memcpy(qi[qi_w].d, b, need); qi_w = (qi_w + 1) % QIN; }
}
static void post(int op, const void *d, int n) { if ((qc_w + 1) % QOUT == qc_r) { klog("bluetooth: too many commands\n"); return; } w16(qc[qc_w].d, op); qc[qc_w].d[2] = (u8)n; if (n) memcpy(qc[qc_w].d + 3, d, n); qc[qc_w].n = n + 3; qc_w = (qc_w + 1) % QOUT; }
static void frame(Con *c, int cid, const u8 *d, int n) {                  /* cut into what the chip takes at once */
    u8 b[1100]; int at = 0, m = c->le && !shared_ ? lelen : len_; if (m < 27) m = 27; if (m > 1021) m = 1021; if (n > 1090) return; w16(b, n); w16(b + 2, cid); memcpy(b + 4, d, n); n += 4;
    while (at < n) { int k = n - at > m ? m : n - at; if ((qa_w + 1) % QOUT == qa_r) { klog("bluetooth: too much to send\n"); return; } w16(qa[qa_w].d, c->h | (at ? 1 << 12 : 0)); w16(qa[qa_w].d + 2, k); memcpy(qa[qa_w].d + 4, b + at, k); qa[qa_w].n = k + 4; qa[qa_w].le = c->le; qa_w = (qa_w + 1) % QOUT; at += k; }
}
static void event(const u8 *p, int n); static void chunk(const u8 *p, int n); static int pumping;
static void pump(void) {
    static u64 hold; int i, r; if (pumping) return; pumping = 1; btusb_poll(); if (!din_ && done_at && ticks_ms() - done_at > 1500) done_at = 0, btusb_deaf();      /* somebody has got something from us, and says nothing at all? */
    for (i = 0; i < QIN && qi_r != qi_w; i++) { if (qi[qi_r].acl) chunk(qi[qi_r].d, qi[qi_r].n); else event(qi[qi_r].d, qi[qi_r].n); qi_r = (qi_r + 1) % QIN; }
    if (credit <= 0 && cmd_at && ticks_ms() - cmd_at > 3000) credit = 1;      /* it never said that it takes more */
    if (ticks_ms() < hold) { pumping = 0; return; }                    /* the chip is busy: the same again a little later, and nobody stands still meanwhile */
    while (qc_r != qc_w && credit > 0) { if ((r = btusb_command(qc[qc_r].d, qc[qc_r].n)) < 0) { hold = ticks_ms() + 10; pumping = 0; return; } if (!r) klog("bluetooth: the chip did not take command %02x%02x\n", qc[qc_r].d[1], qc[qc_r].d[0]); credit--; cmd_at = ticks_ms(); qc_r = (qc_r + 1) % QOUT; }
    while (qa_r != qa_w) { volatile int *r_ = qa[qa_r].le && !shared_ ? &leroom : &room; if (!of(r16(qa[qa_r].d) & 0xfff)) { qa_r = (qa_r + 1) % QOUT; continue; } if (*r_ <= 0) break; { u64 t = BS->RaiseTPL(16); (*r_)--; BS->RestoreTPL(t); } if ((r = btusb_data(qa[qa_r].d, qa[qa_r].n)) < 0) { u64 t = BS->RaiseTPL(16); (*r_)++; BS->RestoreTPL(t); hold = ticks_ms() + 10; break; } dout_++; if (!r && dbad_++ < 5) klog("bluetooth: the chip did not take a packet of %d bytes\n", qa[qa_r].n); qa_r = (qa_r + 1) % QOUT; }
    pumping = 0;
}
static u64 alive; static volatile int cancel_; static void snooze(void) { alive = ticks_ms(); if (fib_on()) fib_sleep(alive + 2); else { tell_number(); check_break(); drowse(1000); } }
#define WAIT(done, ms) { u64 end_ = ticks_ms() + (ms); for (;;) { int late_ = ticks_ms() >= end_; pump(); if ((done) || late_ || quit_ || cancel_) break; snooze(); } }
/* a command, and its answer: what it says first (0: well), 0x100: none. The rest is in ret */
static int cmd(int op, const void *d, int n) { want_op = op; got_op = 0; nret = 0; post(op, d, n); WAIT(got_op, 4000) want_op = 0; if (!got_op && !cancel_) klog("bluetooth: no answer to %04x\n", op); return got_op ? ret[0] : 0x100; }
static int cmd1(int op, int v) { u8 b = (u8)v; return cmd(op, &b, 1); }

/* ---- channels ---- */
static int sig_id = 1; static void sig(Con *c, int code, int id, const u8 *d, int n) { u8 b[64]; b[0] = (u8)code; b[1] = (u8)id; w16(b + 2, n); if (n) memcpy(b + 4, d, n); frame(c, c->le ? 5 : 1, b, n + 4); }
static int next_id(void) { sig_id = sig_id % 200 + 1; return sig_id; }
static Ch *ch_of(Con *c, int psm) { int i; for (i = 0; i < CHS; i++) if (c->ch[i].st && c->ch[i].psm == psm) return &c->ch[i]; return 0; } static Ch *ch_l(Con *c, int l) { int i; for (i = 0; i < CHS; i++) if (c->ch[i].st && c->ch[i].lcid == l) return &c->ch[i]; return 0; }
static Ch *ch_new(Con *c, int psm) { static int turn; int i; for (i = 0; i < CHS && c->ch[i].st; i++); if (i == CHS) return 0; memset(&c->ch[i], 0, sizeof(Ch)); c->ch[i].psm = psm; c->ch[i].mtu = 672; c->ch[i].lcid = 0x40 + (turn = (turn + 1) & 127) * CHS + i; return &c->ch[i]; }      /* never the number of one that was given up a moment ago */
static void ch_agree(Con *c, Ch *h) { u8 b[8]; w16(b, h->rcid); w16(b + 2, 0); b[4] = 1; b[5] = 2; w16(b + 6, 1000); h->st = 2; h->asked = 1; sig(c, 4, next_id(), b, 8); }
static Ch *ch_ask(Con *c, int psm) { u8 b[4]; Ch *h = ch_new(c, psm); if (!h) return 0; h->st = h->mine = 1; h->id = next_id(); w16(b, psm); w16(b + 2, h->lcid); sig(c, 2, h->id, b, 4); return h; }
static void ch_shut(Con *c, Ch *h) { u8 b[4]; w16(b, h->rcid); w16(b + 2, h->lcid); if (h->st > 1) sig(c, 6, next_id(), b, 4); h->st = 0; }
static int agreed_(void); static void ch_answer(Con *c, Ch *h, int res) { u8 b[8]; w16(b, res > 1 ? 0 : h->lcid); w16(b + 2, h->rcid); w16(b + 4, res); w16(b + 6, res == 1 ? 1 : 0); sig(c, 3, h->id, b, 8); if (!res) ch_agree(c, h); else if (res > 1) h->st = 0; }
static const char *refusal(int r) { return r == 2 ? "it knows nothing of it" : r == 3 ? "it wants a safer line" : r == 4 ? "it has no room" : "no reason given"; }
static int rf_welcome(Con *c); static void rf_came(Con *c, Ch *h), rf_in(Con *c, Ch *h, const u8 *p, int n);
static void signals(Con *c, const u8 *p, int n) {
    while (n >= 4) { int code = p[0], id = p[1], l = r16(p + 2); const u8 *d = p + 4; u8 b[16]; Ch *h; if (l > n - 4) return;
        if (code == 2 && l >= 4) { int psm = r16(d); if ((h = c->b && (c->b->snd ? psm == 0x19 || psm == 1 || psm == 0x17 || (psm == 3 && rf_welcome(c)) : psm == 0x11 || psm == 0x13) ? ch_new(c, psm) : 0)) { h->rcid = r16(d + 2); h->id = id; if (psm == 0x19) { Ch *o = ch_l(c, c->asig); if (o && o->st != 3 && !agreed_()) o->psm |= LEFT, o = 0, klog("bluetooth: both have asked for the channel for sound: theirs is taken\n"); if (!o) c->asig = h->lcid; else c->amed = h->lcid; } if (psm == 0x17) c->actl = h->lcid; if (psm == 3) rf_came(c, h); if (c->enc > 0 || psm == 1) ch_answer(c, h, 0); else { h->st = 4; ch_answer(c, h, 1); } } else { w16(b, 0); w16(b + 2, r16(d + 2)); w16(b + 4, 2); w16(b + 6, 0); sig(c, 3, id, b, 8); } }
        else if (code == 3 && l >= 8) { int i; for (i = 0; i < CHS; i++) if (c->ch[i].st == 1 && c->ch[i].id == id) { h = &c->ch[i]; if (h->psm & LEFT) { if (!r16(d + 4)) h->rcid = r16(d), h->st = 2, ch_shut(c, h); else if (r16(d + 4) != 1) h->st = 0; } else if (!r16(d + 4)) { h->rcid = r16(d); c->pend = 0; ch_agree(c, h); } else if (r16(d + 4) != 1) { klog("bluetooth: channel %x refused, %d (%s), %s\n", h->psm, r16(d + 4), refusal(r16(d + 4)), c->enc > 0 ? "encrypted" : "not encrypted"); c->res = r16(d + 4); c->pend = 0; h->st = 0; } else { c->pend = 1 + r16(d + 6); klog("bluetooth: channel %x: they ask us to wait (%d)\n", h->psm, r16(d + 6)); } } }
        else if (code == 4 && l >= 4) { if ((h = ch_l(c, r16(d)))) { { int o = 4; while (o + 2 <= l && o + 2 + d[o + 1] <= l) { if ((d[o] & 127) == 1 && d[o + 1] == 2) h->mtu = r16(d + o + 2); o += 2 + d[o + 1]; } } w16(b, h->rcid); w16(b + 2, r16(d + 2) & 1); w16(b + 4, 0); sig(c, 5, id, b, 6); if (!(r16(d + 2) & 1)) h->cin = 1; if (!h->asked) ch_agree(c, h); if (h->cin && h->cout) h->st = 3; } }
        else if (code == 5 && l >= 6) { if ((h = ch_l(c, r16(d)))) { if (!r16(d + 4)) { h->cout = 1; if (h->cin) h->st = 3; } else { u8 e[4]; w16(e, h->rcid); w16(e + 2, 0); if (h->cout != -1) { h->cout = -1; sig(c, 4, next_id(), e, 4); } } } }      /* it wants none of that: then without any wishes */
        else if (code == 6 && l >= 4) { sig(c, 7, id, d, 4); if ((h = ch_l(c, r16(d)))) h->st = 0; }
        else if (code == 8) sig(c, 9, id, d, l > 40 ? 40 : l);
        else if (code == 10 && l >= 2) { memset(b, 0, 12); w16(b, r16(d)); if (r16(d) == 2) sig(c, 11, id, b, 8); else if (r16(d) == 3) { b[4] = 2; sig(c, 11, id, b, 12); } else { w16(b + 2, 1); sig(c, 11, id, b, 4); } }
        else if (code == 0x12 && l >= 8 && c->le) { int lo = r16(d), hi = r16(d + 2), la = r16(d + 4), to = r16(d + 6), ok = lo >= 6 && lo <= hi && hi <= 3200 && la < 500 && to >= 10 && to <= 3200 && to * 4 > (1 + la) * hi; w16(b, !ok); sig(c, 0x13, id, b, 2); if (ok) { memset(b, 0, 14); w16(b, c->h); memcpy(b + 2, d, 8); post(0x2013, b, 14); } }
        p += 4 + l; n -= 4 + l; }
}

/* ---- values: ATT ---- */
static u8 att[600]; static volatile int natt; static u8 smpb[8][72]; static int nsmp; static u8 sdpb[1100]; static volatile int nsdp;
static void att_in(Con *c, const u8 *p, int n) {
    u8 b[8]; if (n < 1) return; if (p[0] == 0x1B) return; if (p[0] == 0x1D) { b[0] = 0x1E; frame(c, 4, b, 1); return; } if (p[0] == 2) { b[0] = 3; w16(b + 1, 512); frame(c, 4, b, 3); return; }
    if (!(p[0] & 1) && p[0] < 0x40 && p[0] != 0x1E) { b[0] = 1; b[1] = p[0]; w16(b + 2, n > 2 ? r16(p + 1) : 0); b[4] = 0x0A; frame(c, 4, b, 5); return; } if (p[0] & 1 && p[0] < 0x40) { if (n > (int)sizeof att) n = sizeof att; memcpy(att, p, n); natt = n; }
}
static int ask(Con *c, const u8 *p, int n) { int h = c->h; natt = 0; frame(c, 4, p, n); WAIT(natt || !c->on || c->h != h, 8000) return c->on && natt && att[0] == p[0] + 1 ? natt : 0; }
static void sdp_serve(Con *c, Ch *h, const u8 *d, int n), avctp_in(Con *c, Ch *h, const u8 *p, int n), avdtp_in(Con *c, Ch *h, const u8 *p, int n);
static int whole(Con *c, const u8 *p, int n) {                            /* p: what came for connection c, a whole frame */
    int cid = r16(p + 2); const u8 *d = p + 4; Ch *h; n -= 4; if (cid == 1 || cid == 5) signals(c, d, n); else if (c->le && cid == 4) { if (!fast(c, p, n + 4)) att_in(c, d, n); } else if (c->le && cid == 6) { if (n > 0 && n <= 71 && nsmp < 8) { smpb[nsmp][0] = (u8)n; memcpy(smpb[nsmp++] + 1, d, n); } }
    else if (!c->le && (h = ch_l(c, cid))) { if (c->b && c->b->snd && !(h->psm == 1 && h->mine)) { if (h->psm == 1) sdp_serve(c, h, d, n); else if (h->psm == 3) rf_in(c, h, d, n); else if (h->psm == 0x17) avctp_in(c, h, d, n); else if (h->psm == 0x19) { if (h->lcid != c->asig && !agreed_()) c->asig = h->lcid; if (h->lcid == c->asig) avdtp_in(c, h, d, n); } } else if (h->psm == 1 && n <= (int)sizeof sdpb) { memcpy(sdpb, d, n); nsdp = n; } else fast(c, p, n + 4); } return 0;
}
static void chunk(const u8 *p, int n) {
    Con *c = of(r16(p) & 0xfff); int part = r16(p) >> 12 & 3; if (!c || n < 5) return; p += 4; n -= 4; if (part != 1) { if (n < 4) return; c->need = r16(p) + 4; c->got = 0; if (c->need > (int)sizeof c->in) { c->need = 0; return; } } else if (!c->need) return;
    if (c->got + n > c->need) { c->need = 0; return; } memcpy(c->in + c->got, p, n); c->got += n; if (c->got == c->need) { c->need = 0; whole(c, c->in, c->got); }
}

/* ---- found nearby, and what the chip tells ---- */
typedef struct { u8 addr[6]; int le, kind, hid, rssi, clk, psr; char name[40]; } Near; static Near near_[40]; static int nnear, adding; static Bond *knocks; static u8 knock_at[7];
static int auth_done, auth_st, pin_kind; static Near *pairing; static u32 shown; static volatile int show_; static int con_st;
static const char *text_of(int s) { return s == 4 ? "it does not answer" : s == 5 ? "the pairing was refused" : s == 6 ? "it has forgotten this PC" : s == 8 ? "the connection broke off" : s == 0x13 ? "it hung up" : s == 0x16 ? "hung up" : s == 0x18 ? "it does not want to be paired now" : s == 0x3E ? "the connection did not come about" : s == 0x100 ? "the chip does not answer" : s == 9 || s == 0xD || s == 0x14 ? "it has no room for another connection" : s == 0xF || s == 0x1F ? "it gave no reason" : s == 0x22 ? "it stopped answering" : s == 0x15 ? "it switches off" : ""; }
static void eir(Near *f, const u8 *p, int n) {
    int i; while (n > 1 && p[0] && p[0] < n) { int l = p[0] - 1, t = p[1]; const u8 *d = p + 2; if ((t == 8 || t == 9) && l > 0 && (t == 9 || !f->name[0])) { for (i = 0; i < l && i < 39; i++) f->name[i] = d[i] > 31 && d[i] != 127 ? (char)d[i] : '?'; f->name[i] = 0; }
        else if (t == 2 || t == 3) { for (i = 0; i + 1 < l; i += 2) if (r16(d + i) == 0x1812 || r16(d + i) == 0x1124) f->hid = 1; } else if (t == 0x19 && l >= 2) { int a = r16(d); if (a >> 6 == 15) { f->hid = 1; f->kind = a == 0x3C1 ? 1 : a == 0x3C2 ? 2 : f->kind; } }
        n -= p[0] + 1; p += p[0] + 1; }
}
static Near *near_of(const u8 *a, int le) { int i; for (i = 0; i < nnear; i++) if (!memcmp(near_[i].addr, a, 6) && !near_[i].le == !le) return &near_[i]; if (nnear == 40) return 0; memset(&near_[nnear], 0, sizeof(Near)); memcpy(near_[nnear].addr, a, 6); near_[nnear].le = le; return &near_[nnear++]; }
static void cod(Near *f, const u8 *c) { if ((c[1] & 31) == 5) { f->hid = 1; f->kind = c[0] >> 6 & 3; } else if ((c[1] & 31) == 4) { f->hid = 1; f->kind = 4; } }      /* 4: headphones, speakers */
static Con *con_new(int h, const u8 *a, int le, int at) { int i; Con *c; for (i = 0; i < CONS && con[i].on; i++); if (i == CONS) return 0; c = &con[i]; memset(c, 0, sizeof *c); c->on = 1; c->h = h; c->le = le; c->at = at; c->hid = -1; c->since = ticks_ms(); memcpy(c->addr, a, 6); return c; }
static Bond *bond_of(const u8 *a, int le) { int i; for (i = 0; i < BONDS; i++) if (bond[i].have && !bond[i].le == !le && (!memcmp(bond[i].addr, a, 6) || (le && bond[i].id && bt_mine(bond[i].irk, a)))) return &bond[i]; return 0; }
static void hs_gone(Con *c, int reason); static void gone(Con *c, int reason) { int was = c->ready; c->ready = 0; c->cut = reason; hs_gone(c, reason); if (c->hid >= 0) air_close(c->hid); klog("bluetooth: %s is gone (%x %s), %s, after %d s\n", c->b ? c->b->name : "one that was not in yet", reason, text_of(reason), c->mine ? "as we wanted" : "not from us", (int)((ticks_ms() - c->since) / 1000)); (void)was; c->on = 0; c->hid = -1; }
static void drop(Con *c, int reason) { u8 b[3]; c->mine = 1; w16(b, c->h); b[2] = (u8)reason; post(0x0406, b, 3); }
static Con *con_a(const u8 *a, int le) { int i; for (i = 0; i < CONS; i++) if (con[i].on && !con[i].le == !le && !memcmp(con[i].addr, a, 6)) return &con[i]; return 0; }
static void adverts(const u8 *p, int n) {
    int k = p[0]; p++; n--; while (k-- > 0 && n >= 9) { int l = p[8], t = p[0]; u8 a[6]; Bond *b; Near *f; if (l + 10 > n) return; memcpy(a, p + 2, 6);
        if ((b = bond_of(a, 1)) && !b->off && !adding && (t == 0 || t == 1) && !knocks && !job && ticks_ms() > b->not_before) { int i; for (i = 0; i < CONS && !(con[i].on && con[i].b == b); i++); if (i == CONS) { knocks = b; memcpy(knock_at, a, 6); knock_at[6] = p[1] & 1; } }
        if (adding && (f = near_of(a, 1 + (p[1] & 1)))) { eir(f, p + 9, l); f->rssi = (signed char)p[9 + l]; } p += l + 10; n -= l + 10; }
}
static void talk_event(int st, int h, const u8 *a), talk_cut(int h, int reason);
static void event(const u8 *p, int n) {
    int e = p[0], l = p[1], i; const u8 *d = p + 2; Con *c; Near *f; Bond *b; u8 o[40]; (void)n;
    if (e == 0x0E && l >= 3) { credit = d[0]; if (want_op && r16(d + 1) == want_op) { nret = l - 3; memcpy(ret, d + 3, nret); if (!nret) ret[0] = 0; got_op = 1; } }
    else if (e == 0x0F && l >= 4) { credit = d[1]; if (want_op && r16(d + 2) == want_op) { ret[0] = d[0]; nret = 1; got_op = 1; } }
    else if (e == 0x02 || e == 0x22) { int k = d[0]; for (i = 0; i < k && 1 + (i + 1) * 14 <= l; i++) { const u8 *q = d + 1 + i * 14; if (adding && (f = near_of(q, 0))) { f->psr = q[6]; if (e == 2) cod(f, q + 9), f->clk = r16(q + 12); else cod(f, q + 8), f->clk = r16(q + 11), f->rssi = (signed char)q[13]; } } }
    else if (e == 0x2F && l > 14) { if (adding && (f = near_of(d + 1, 0))) { f->psr = d[7]; cod(f, d + 9); f->clk = r16(d + 12); f->rssi = (signed char)d[14]; eir(f, d + 15, l - 15); } }
    else if (e == 0x12 && l >= 8) klog("bluetooth: %s leads the connection now (%x)\n", d[7] ? "the other side" : "this PC", d[0]);
    else if (e == 0x07 && l > 7) { if ((f = near_of(d + 1, 0)) && !d[0]) { for (i = 0; i < 39 && i < l - 7 && d[7 + i]; i++) f->name[i] = d[7 + i] > 31 ? (char)d[7 + i] : '?'; f->name[i] = 0; } auth_done |= 4; }
    else if (e == 0x04 && l >= 10 && d[9] != 1) { memcpy(o, d, 6); o[6] = 0x0D; post(0x042A, o, 7); klog("bluetooth: a link for voices was asked for, and refused\n"); }      /* only we open one */
    else if (e == 0x2C && l >= 9) { talk_event(d[0], r16(d + 1) & 0xfff, d + 3); if (!d[0] && l >= 17) klog("bluetooth: call: link %x, kind %d, every %d x 0.625 ms, again %d, %d and %d bytes in the air, codec %d\n", r16(d + 1), d[9], d[10], d[11], r16(d + 12), r16(d + 14), d[16]); }
    else if (e == 0x04 && l >= 10) { b = bond_of(d, 0); if (b && b->off) b = 0; memcpy(o, d, 6); if (b) { o[6] = 1; post(0x0409, o, 7); } else { o[6] = 0x0F; post(0x040A, o, 7); klog("bluetooth: a stranger was turned away\n"); } }
    else if (e == 0x03 && l >= 11) { con_st = d[0]; klog("bluetooth: a connection: %x %s\n", d[0], text_of(d[0])); if (!d[0] && d[9] == 1 && !con_a(d + 3, 0) && (c = con_new(r16(d + 1) & 0xfff, d + 3, 0, 0))) c->b = bond_of(d + 3, 0), c->pend = 0; auth_done |= 1; }
    else if (e == 0x05 && l >= 4) { if ((c = of(r16(d + 1) & 0xfff))) gone(c, d[3]); else talk_cut(r16(d + 1) & 0xfff, d[3]); }
    else if (e == 0x06 && l >= 3) { auth_st = d[0]; auth_done |= 2; }
    else if ((e == 0x08 && l >= 4) || (e == 0x30 && l >= 3)) { if ((c = of(r16(d + 1) & 0xfff))) { c->enc = d[0] ? -d[0] : e == 0x30 ? 1 : d[3] ? 1 : 0; if (!c->le) klog("bluetooth: encryption %s (%x)\n", c->enc > 0 ? "on" : "off", d[0]); if (c->enc > 0) for (i = 0; i < CHS; i++) if (c->ch[i].st == 4) ch_answer(c, &c->ch[i], 0); if (!d[0] && !c->enc && c->ready) drop(c, 0x13); } }
    else if (e == 0x17 && l >= 6) { b = bond_of(d, 0); memcpy(o, d, 6); if (b && !(pairing && !pairing->le && !memcmp(pairing->addr, d, 6))) { memcpy(o + 6, b->key, 16); post(0x040B, o, 22); } else post(0x040C, o, 6); }
    else if (e == 0x18 && l >= 23) { if (pairing && !memcmp(pairing->addr, d, 6)) { extern u8 bt_newkey[17]; memcpy(bt_newkey, d + 6, 17); auth_done |= 8; } else if ((b = bond_of(d, 0))) { c = con_a(d, 0); if (c && c->enc > 0) { memcpy(b->key, d + 6, 16); save(); } } }
    else if (pairing && !pairing->le && l >= 6 && !memcmp(pairing->addr, d, 6)) { memcpy(o, d, 6);      /* the older kind, being paired: volume 3, part C, 5.2.2 */
        if (e == 0x31) { o[6] = 1; o[7] = 0; o[8] = pairing->kind == 2 || pairing->kind == 4 ? 2 : 3; post(0x042B, o, 9); }
        else if (e == 0x32) auth_done |= 0;
        else if (e == 0x33) { shown = d[6] | d[7] << 8 | d[8] << 16 | (u32)d[9] << 24; show_ = 2; post(0x042C, o, 6); }
        else if (e == 0x34) post(0x042F, o, 6); else if (e == 0x3B) { shown = d[6] | d[7] << 8 | d[8] << 16 | (u32)d[9] << 24; show_ = 1; }
        else if (e == 0x16) { char q[17]; memset(q, 0, 17); if (pairing->kind == 2 || pairing->kind == 4) strcpy(q, "0000"); else { u32 r; random_bytes(&r, 4); shown = r % 1000000; snprintf(q, 17, "%06u", shown); show_ = 1; } o[6] = (u8)strlen(q); memcpy(o + 7, q, 16); post(0x040D, o, 23); } }
    else if (e == 0x31 || e == 0x33 || e == 0x34 || e == 0x16) { memcpy(o, d, 6); o[6] = 0x18; if (e == 0x31) post(0x0434, o, 7); else post(e == 0x33 ? 0x042D : e == 0x34 ? 0x0430 : 0x040E, o, 6); }      /* nobody pairs unasked */
    else if (e == 0x3E && l > 1) { if (d[0] == 2) adverts(d + 1, l - 1); else if ((d[0] == 1 || d[0] == 10) && l >= 12) { con_st = d[1]; if (!d[1] && !of(r16(d + 2) & 0xfff) && (c = con_new(r16(d + 2) & 0xfff, d + 6, 1, d[5] & 1))) { nsmp = 0; c->interval = r16(d + (d[0] == 1 ? 12 : 24)); } auth_done |= 1; } else if (d[0] == 3 && l >= 6) { if ((c = of(r16(d + 2) & 0xfff)) && !d[1]) c->interval = r16(d + 4); } }
}
u8 bt_newkey[17];

/* ---- Low Energy: pairing. Both sides show who they are, agree on a key, and check that they have the same one ---- */
static int smp_get(Con *c, int code, u8 *o, int n, int ms) {               /* the next message. code 0: any */
    int h = c->h, k; for (;;) { WAIT(nsmp || !c->on || c->h != h, ms) if (!c->on || c->h != h || !nsmp) { strcpy(why, c->on && c->h == h ? "it stopped answering" : "it hung up"); return 0; } k = smpb[0][0]; memset(o, 0, n); memcpy(o, smpb[0] + 1, k < n ? k : n); nsmp--; memmove(smpb[0], smpb[1], sizeof smpb[0] * 7);
        if (o[0] == 5) { snprintf(why, sizeof why, o[1] == 4 ? "the number was not the same" : o[1] == 1 ? "no number was typed" : "it refused (%d)", o[1]); return 0; } if (o[0] == 0x0B || o[0] == 0x0E) continue; if (code && o[0] != code) { snprintf(why, sizeof why, "it says %02x instead of %02x", o[0], code); return 0; } return k; }
}
static void smp_no(Con *c, int r) { u8 b[2]; b[0] = 5; b[1] = (u8)r; frame(c, 6, b, 2); }
static int encrypt(Con *c, const u8 *rnd, int ediv, const u8 *key) { u8 b[28]; int h = c->h, s; c->enc = 0; w16(b, h); if (rnd) memcpy(b + 2, rnd, 8); else memset(b + 2, 0, 8); w16(b + 10, ediv); memcpy(b + 12, key, 16); s = cmd(0x2019, b, 28); if (s) return -s; WAIT(c->enc || !c->on || c->h != h, 10000) return !c->on || c->h != h ? -8 : c->enc ? c->enc : -0x100; }
static int smp(Con *c, Near *f, Bond *b) {
    u8 preq[7] = { 1, 1, 0, 0x0D, 16, 0, 3 }, pres[72], m[72], n[72], tk[16], mr[16], sr[16], conf[16], key[16], a1[7], a2[7], d[32], pub[64], peer[64], dh[32], mac[16]; int i, sc, way, io, need; nsmp = 0; memset(tk, 0, 16);      /* way: 0 nothing to compare, 1 a number is typed there, 2 both show one */
    memcpy(a1, me, 6); a1[6] = 0; memcpy(a2, c->addr, 6); a2[6] = (u8)c->at; frame(c, 6, preq, 7); if (!smp_get(c, 2, pres, 72, 10000)) return 0; sc = pres[3] >> 3 & 1; io = pres[1]; if (pres[4] < 16) { smp_no(c, 6); strcpy(why, "it only knows short keys, which are not safe"); return 0; }
    way = io == 2 ? 1 : io == 4 ? (sc ? 2 : 1) : io == 1 && sc ? 2 : 0; if (way == 1) { random_bytes(&shown, 4); shown %= 1000000; tk[0] = (u8)shown; tk[1] = (u8)(shown >> 8); tk[2] = (u8)(shown >> 16); show_ = 1; }
    if (!sc) { u8 cc[17]; random_bytes(mr, 16); bt_c1(tk, mr, preq, pres, 0, a1, a2[6], a2, conf); cc[0] = 3; memcpy(cc + 1, conf, 16); frame(c, 6, cc, 17); if (!smp_get(c, 3, m, 72, 60000)) return 0; cc[0] = 4; memcpy(cc + 1, mr, 16); frame(c, 6, cc, 17); if (!smp_get(c, 4, n, 72, 30000)) return 0; memcpy(sr, n + 1, 16);
        bt_c1(tk, sr, preq, pres, 0, a1, a2[6], a2, conf); if (memcmp(conf, m + 1, 16)) { smp_no(c, 4); strcpy(why, "the number was not the same"); return 0; } bt_s1(tk, sr, mr, key); }
    else { u8 x[65]; do random_bytes(d, 32); while (!bt_public(d, pub)); x[0] = 12; memcpy(x + 1, pub, 64); frame(c, 6, x, 65); if (!smp_get(c, 12, m, 72, 30000)) return 0; memcpy(peer, m + 1, 64); if (!memcmp(peer, pub, 32) || !bt_shared(d, peer, dh)) { smp_no(c, 11); strcpy(why, "its key is not a proper one"); return 0; } 
        for (i = 0; i < (way == 1 ? 20 : 1); i++) { int z = way == 1 ? 0x80 | (shown >> i & 1) : 0; random_bytes(mr, 16); if (way == 1) { bt_f4(pub, peer, mr, z, conf); x[0] = 3; memcpy(x + 1, conf, 16); frame(c, 6, x, 17); } if (!smp_get(c, 3, m, 72, 60000)) return 0; x[0] = 4; memcpy(x + 1, mr, 16); frame(c, 6, x, 17); if (!smp_get(c, 4, n, 72, 30000)) return 0; memcpy(sr, n + 1, 16); bt_f4(peer, pub, sr, z, conf); if (memcmp(conf, m + 1, 16)) { smp_no(c, 4); strcpy(why, "the number was not the same"); return 0; } }
        if (way == 2) { extern int bt_same(u32 v); shown = bt_g2(pub, peer, mr, sr); if (!bt_same(shown)) { smp_no(c, 12); strcpy(why, "the numbers were not the same"); return 0; } }
        { u8 io1[3], io2[3]; io1[0] = preq[1]; io1[1] = preq[2]; io1[2] = preq[3]; memcpy(io2, pres + 1, 3); bt_f5(dh, mr, sr, a1, a2, mac, key); bt_f6(mac, mr, sr, tk, io1, a1, a2, conf); x[0] = 13; memcpy(x + 1, conf, 16); frame(c, 6, x, 17); if (!smp_get(c, 13, m, 72, 30000)) return 0; bt_f6(mac, sr, mr, tk, io2, a2, a1, conf); if (memcmp(conf, m + 1, 16)) { smp_no(c, 11); strcpy(why, "its key is not the same"); return 0; } } }
    if ((i = encrypt(c, 0, 0, key)) != 1) { snprintf(why, sizeof why, "the line cannot be encrypted (%x)", -i); return 0; } memset(b->rnd, 0, 8); b->ediv = 0; memcpy(b->key, key, 16); b->ktype = sc ? 1 : 0; b->id = 0; memcpy(b->addr, c->addr, 6); b->le = 1 + c->at;
    need = pres[6] & 3; if (sc) need &= 2; else if (!(need & 1)) { strcpy(why, "it does not keep a key"); return 0; }      /* now it hands over what it wants to be known by later */
    while (need) { i = smp_get(c, 0, m, 72, 6000); if (!i) { if (sc && c->on) break; return 0; } if (m[0] == 6) memcpy(b->key, m + 1, 16); else if (m[0] == 7) { b->ediv = r16(m + 1); memcpy(b->rnd, m + 3, 8); need &= ~1; } else if (m[0] == 8) { memcpy(b->irk, m + 1, 16); for (io = i = 0; i < 16; i++) io |= b->irk[i]; b->id = io != 0; } else if (m[0] == 9) { b->le = 1 + (m[1] & 1); memcpy(b->addr, m + 2, 6); need &= ~2; } } return 1;
}
/* what it can do: the services for keyboards and mice (0x1812), in them the description and the reports */
static int gatt(Con *c, Bond *b) {
    u8 q[16]; int from = 1, i, n, l, s, e, any = 0; b->nmap = b->nrep = b->led = 0; q[0] = 2; w16(q + 1, 185); ask(c, q, 3);
    while (from) { q[0] = 6; w16(q + 1, from); w16(q + 3, 0xffff); w16(q + 5, 0x2800); w16(q + 7, 0x1812); if (!(n = ask(c, q, 9)) || n < 5) break; s = r16(att + 1); e = r16(att + 3); from = e == 0xffff || e < from ? 0 : e + 1; any++;
        { struct { int v, u, end; } ch[32]; int nc = 0, at = s, k; while (at <= e && at > 0) { q[0] = 8; w16(q + 1, at); w16(q + 3, e); w16(q + 5, 0x2803); if (!(n = ask(c, q, 7)) || (l = att[1]) < 7) break; k = at; for (i = 2; i + l <= n; i += l) { at = r16(att + i) + 1; if (nc) ch[nc - 1].end = r16(att + i) - 1; if (nc < 32) { ch[nc].v = r16(att + i + 3); ch[nc].u = l == 7 ? r16(att + i + 5) : 0; ch[nc++].end = e; } } if (n < 2 + l || at <= k) break; }
          for (k = 0; k < nc; k++) {
              if (ch[k].u == 0x2A4B && !b->nmap) { int off = 0; for (;;) { q[0] = off ? 12 : 10; w16(q + 1, ch[k].v); w16(q + 3, off); if (!(n = ask(c, q, off ? 5 : 3)) || n < 2) break; if (off + n - 1 > MAPS) break; memcpy(b->map + off, att + 1, n - 1); off += n - 1; if (off > MAPS - 2) break; } b->nmap = off; }
              else if (ch[k].u == 0x2A4E) { q[0] = 0x52; w16(q + 1, ch[k].v); q[3] = 1; frame(c, 4, q, 4); }      /* full reports, not the simple ones */
              else if (ch[k].u == 0x2A4D) { int id = 0, type = 1, cccd = 0, dl = 0, a = ch[k].v + 1; while (a <= ch[k].end) { q[0] = 4; w16(q + 1, a); w16(q + 3, ch[k].end); if (!(n = ask(c, q, 5)) || att[1] != 1 || n < 6) break; l = a; for (i = 2; i + 4 <= n; i += 4) { a = r16(att + i) + 1; if (r16(att + i + 2) == 0x2902) cccd = r16(att + i); if (r16(att + i + 2) == 0x2908) dl = r16(att + i); } if (a <= l) break; }
                  if (dl) { q[0] = 10; w16(q + 1, dl); if (ask(c, q, 3) >= 3) id = att[1], type = att[2]; }
                  if (type == 1 && cccd && b->nrep < REPS) { q[0] = 0x12; w16(q + 1, cccd); w16(q + 3, 1); if (ask(c, q, 5)) { b->rep[b->nrep].handle = ch[k].v; b->rep[b->nrep++].id = id; } } else if (type == 2 && !b->led) b->led = ch[k].v, b->ledid = id; } } } }
    if (!c->on) { strcpy(why, "it hung up"); return 0; } if (!any) strcpy(why, "it is neither a keyboard nor a mouse"); else if (!b->nmap || !b->nrep) strcpy(why, "it does not describe itself"); return any && b->nmap && b->nrep;
}

/* ---- the older kind: the description. Asked for as the list of descriptions of the HID service (attribute 0x0206) ---- */
/* asks for all of it, piece by piece. pat: which services, how much at once, which attributes. Gives how many bytes came */
static int sdp_ask(Con *c, Ch *h, const u8 *pat, int np, u8 *all, int max) {
    u8 q[64]; int n = 0, cont = 0; u8 cs[17]; cs[0] = 0;
    do { int k; q[0] = 6; q[1] = 0; q[2] = (u8)++cont; memcpy(q + 5, pat, np); k = 5 + np; memcpy(q + k, cs, 1 + cs[0]); k += 1 + cs[0]; q[3] = 0; q[4] = (u8)(k - 5); nsdp = 0; frame(c, h->rcid, q, k); WAIT(nsdp || !c->on, 6000) if (!nsdp || sdpb[0] != 7 || nsdp < 8) break; k = sdpb[5] << 8 | sdpb[6]; if (k > nsdp - 8 || n + k > max) break; memcpy(all + n, sdpb + 7, k); n += k; if (sdpb[7 + k] > 16 || 8 + k + sdpb[7 + k] > nsdp) break; memcpy(cs, sdpb + 7 + k, 1 + sdpb[7 + k]); } while (cs[0] && cont < 40); return n;
}
static int sdp(Con *c, Bond *b) {
    static u8 all[2048]; static const u8 pat[] = { 0x35, 3, 0x19, 0x11, 0x24, 0x03, 0xF0, 0x35, 3, 0x09, 0x02, 0x06 }; int n, i; Ch *h; ch_ask(c, 1); h = ch_of(c, 1); if (!h) return 0; WAIT(h->st == 3 || !h->st || !c->on, 8000) if (h->st != 3) { strcpy(why, "it does not say what it is"); return 0; } n = sdp_ask(c, h, pat, sizeof pat, all, sizeof all);
    if (c->on) ch_shut(c, h); for (i = 0; i + 4 < n; i++) if (all[i] == 0x08 && all[i + 1] == 0x22) { int k, o; if (all[i + 2] == 0x25) k = all[i + 3], o = i + 4; else if (all[i + 2] == 0x26) k = all[i + 3] << 8 | all[i + 4], o = i + 5; else continue; if (k < 10 || o + k > n) continue; if (k > MAPS) { strcpy(why, "its description is too long"); return 0; } memcpy(b->map, all + o, k); b->nmap = k; return 1; } strcpy(why, "it is neither a keyboard nor a mouse"); return 0;
}
static int numbered(const u8 *p, int n) { int i = 0; while (i < n) { int l = p[i] & 3; if (l == 3) l = 4; if ((p[i] & 0xFC) == 0x84) return 1; i += 1 + l; } return 0; }
static int begin_hid(Con *c, Bond *b) { c->keys_then = numbered(b->map, b->nmap); c->b = b; c->hid = air_open(b->map, b->nmap, b->name); if (c->hid < 0) { strcpy(why, "it has neither keys nor a pointer that sildenOS knows"); return 0; } c->ready = 1; c->need = 0; b->not_before = 0; return 1; }
static int channels(Con *c, int wait) {                                    /* both channels of the HID profile. wait: it may open them itself */
    Ch *a, *b; WAIT(!c->on || ((a = ch_of(c, 0x13)) && a->st == 3), wait) if (c->on && !ch_of(c, 0x11)) ch_ask(c, 0x11); WAIT(!c->on || ((a = ch_of(c, 0x11)) ? a->st == 3 : 1), 8000) if (c->on && ch_of(c, 0x11) && !ch_of(c, 0x13)) ch_ask(c, 0x13); WAIT(!c->on || ((b = ch_of(c, 0x13)) ? b->st == 3 : 1), 8000) a = ch_of(c, 0x11); b = ch_of(c, 0x13); if (c->on && a && b && a->st == 3 && b->st == 3) return 1; strcpy(why, "it does not open its channels"); return 0;
}
static int lock_old(Con *c, int ms) {                                      /* prove who we are, then encrypt */
    u8 h[3]; int s, id = c->h, turn = 0; w16(h, id);
again: if (c->enc > 0) return 1; auth_done &= ~2; if ((s = cmd(0x0411, h, 2))) auth_st = s; else { WAIT(auth_done & 2 || !c->on || c->enc > 0, ms) if (!c->on) { strcpy(why, "it hung up"); return 0; } if (c->enc > 0) return 1; if (!(auth_done & 2)) { strcpy(why, "nothing was typed"); return 0; } s = auth_st; }
    if ((s == 0x23 || s == 0x2A) && turn++ < 2) { klog("bluetooth: both sides wanted to prove who they are (%x)\n", s); WAIT(c->enc > 0 || !c->on, 2500) if (!c->on) { strcpy(why, "it hung up"); return 0; } goto again; }      /* theirs goes first (volume 2, part F, 2.25) */
    if (s) { snprintf(why, sizeof why, "%s (%x)", text_of(s)[0] ? text_of(s) : "the pairing failed", s); return 0; } h[2] = 1; if (!(s = cmd(0x0413, h, 3))) { WAIT(c->enc || !c->on, 6000) } if (c->on && c->enc > 0) return 1; strcpy(why, "the line cannot be encrypted"); return 0;
}

/* ---- headphones. First what they can do is asked for and agreed on (AVDTP: volume "Audio/Video Distribution Transport", chapter 8), over a channel of its own; the sound goes over a second one, in packets like
 * those of internet telephony (RTP). Everything is in SBC, which all of them know. They may also be the ones who ask ---- */
void audio_air(int on); int audio_take(i64 *at, i16 *o, int n), audio_aired(void); void sbc_reset(void); int sbc_frame(const i16 *pcm, int hz, int bitpool, u8 *out), sbc_length(int bitpool);
enum { H_NONE, H_AGREED, H_OPEN, H_PLAYS }; static struct { Con *c; int state, seid, label, id, ans, hz, pool, per, theirs; u8 conf[4], r[200]; volatile int nr; int seq, late, skipped, refused, starts, code, renewed, slow; u32 stamp, sent; i64 at; u64 quiet, asked; double part; } hs; static int agreed_(void) { return hs.state >= H_OPEN; }
static void hs_say(Con *c, int id, const u8 *d, int n) { u8 b[40]; Ch *h = ch_l(c, c->asig); if (!h || h->st != 3 || n > 38) return; hs.label = (hs.label + 1) & 15; hs.id = id; hs.nr = 0; b[0] = (u8)(hs.label << 4); b[1] = (u8)id; if (n) memcpy(b + 2, d, n); frame(c, h->rcid, b, n + 2); }
static int hs_ask(Con *c, int id, const u8 *d, int n) { hs_say(c, id, d, n); WAIT(hs.nr || !c->on, 6000) return c->on && hs.nr >= 2 && (hs.r[0] & 3) == 2; }
static int hs_conf(const u8 *q) { int hz = q[0] & 0x10 ? 48000 : q[0] & 0x20 ? 44100 : 0; if (!hz || !(q[0] & 1) || !(q[1] & 0x10) || !(q[1] & 4) || !(q[1] & 1)) return 0; hs.hz = hz; hs.pool = hz == 48000 ? 51 : 53; if (hs.pool > q[3]) hs.pool = q[3]; if (hs.pool < q[2]) hs.pool = q[2]; if (hs.pool < 2 || hs.pool > 128) return 0;
    hs.conf[0] = hz == 48000 ? 0x11 : 0x21; hs.conf[1] = 0x15; hs.conf[2] = q[2]; hs.conf[3] = (u8)(hs.pool > q[2] ? hs.pool : q[2]); return 1; }
static const u8 *codec_of(const u8 *p, int n) { while (n >= 2 && p[1] + 2 <= n) { if (p[0] == 7 && p[1] >= 6 && !(p[2] >> 4) && !p[3]) return p + 4; n -= p[1] + 2; p += p[1] + 2; } return 0; }
static void avdtp_in(Con *c, Ch *h, const u8 *p, int n) {
    u8 b[24]; int id, k = 2; const u8 *q; if (n < 2 || p[0] >> 2 & 3) return; if (p[0] & 3) {
        if ((p[1] & 63) == 7) {                                               /* the answer to "start" counts however late it is, and to whichever of our questions */
            if ((p[0] & 3) == 2) { if (hs.state == H_OPEN) hs.state = H_PLAYS, hs.refused = 0, klog("bluetooth: the sound starts, after %d ms, question %d\n", (int)(ticks_ms() - hs.asked), hs.starts), hs.starts = hs.slow = 0; }
            else { hs.code = n > 2 ? p[2] : 0; if (hs.refused++ < 5) klog("bluetooth: they do not start the sound: %02x, question %d\n", hs.code, hs.starts); }
            if (hs.id == 7) hs.nr = n; return; }
        if (p[0] >> 4 != hs.label || hs.nr) return; if (n > (int)sizeof hs.r) n = sizeof hs.r; memcpy(hs.r, p, n); id = hs.id; if ((p[0] & 3) == 2) { if (id == 9 && hs.state == H_PLAYS) hs.state = H_OPEN; } hs.nr = n; return; }
    id = p[1] & 63; b[0] = (u8)((p[0] & 0xF0) | 2); b[1] = (u8)id;
    if (id == 1) { b[2] = (u8)(1 << 2 | (hs.state > H_NONE) << 1); b[3] = 0; k = 4; } else if (id == 2 || id == 12) { static const u8 can[] = { 1, 0, 7, 6, 0, 0, 0x31, 0x15, 2, 53 }; memcpy(b + 2, can, 10); k = 12; }
    else if (id == 3) { if (n >= 4 && !hs.state && (q = codec_of(p + 4, n - 4)) && hs_conf(q)) hs.seid = p[3] >> 2, hs.state = H_AGREED, hs.theirs = 1; else { b[0] ^= 1; b[2] = 7; b[3] = hs.state ? 0x13 : 0x29; k = 4; } }
    else if (id == 4) { b[2] = 1; b[3] = 0; b[4] = 7; b[5] = 6; b[6] = b[7] = 0; memcpy(b + 8, hs.conf, 4); k = 12; } else if (id == 6) { if (hs.state == H_AGREED) hs.state = H_OPEN; } else if (id == 7) { if (hs.state == H_OPEN) hs.state = H_PLAYS; } else if (id == 9) { if (hs.state == H_PLAYS) hs.state = H_OPEN; hs.quiet = 0; }
    else if (id == 8 || id == 10) hs.state = H_NONE; else if (id != 13) { b[0] = (u8)((p[0] & 0xF0) | 1); }      /* 13: how long they need, which nobody asked for */
    frame(c, h->rcid, b, k);
}
/* what they may ask about us (SDP): that here is a source of sound, and that it has buttons and a volume (AVRCP 1.6, chapter 8) */
#define AV 0x35,6, 0x19,1,0, 9,0,0x17, 0x35,6, 0x19,0,0x17, 9,1,4
enum { RECS = 4, RFOURS = 4 };                                         /* the last one is only there for a headset whose microphone is switched on. RFOURS: the number of our serial cable (bthands.h) */
static const struct { int uuid[7], n; u8 d[90]; } rec_[RECS] = {
    { { 0x110A, 0x110D, 0x1002, 0x100, 0x19 }, 64, { 9,0,0, 0x0A,0,1,0,1,  9,0,1, 0x35,3, 0x19,0x11,0x0A,  9,0,4, 0x35,16, 0x35,6, 0x19,1,0, 9,0,0x19, 0x35,6, 0x19,0,0x19, 9,1,3,  9,0,5, 0x35,3, 0x19,0x10,2,  9,0,9, 0x35,8, 0x35,6, 0x19,0x11,0x0D, 9,1,3,  9,3,0x11, 9,0,1 } },
    { { 0x110C, 0x110E, 0x1002, 0x100, 0x17 }, 64, { 9,0,0, 0x0A,0,1,0,2,  9,0,1, 0x35,3, 0x19,0x11,0x0C,  9,0,4, 0x35,16, AV,  9,0,5, 0x35,3, 0x19,0x10,2,  9,0,9, 0x35,8, 0x35,6, 0x19,0x11,0x0E, 9,1,5,  9,3,0x11, 9,0,1 } },      /* what can be played and stopped */
    { { 0x110E, 0x110F, 0x1002, 0x100, 0x17 }, 67, { 9,0,0, 0x0A,0,1,0,3,  9,0,1, 0x35,6, 0x19,0x11,0x0E, 0x19,0x11,0x0F,  9,0,4, 0x35,16, AV,  9,0,5, 0x35,3, 0x19,0x10,2,  9,0,9, 0x35,8, 0x35,6, 0x19,0x11,0x0E, 9,1,5,  9,3,0x11, 9,0,2 } },      /* what sets their volume */
    { { 0x111F, 0x1203, 0x1002, 0x100, 3 }, 83, { 9,0,0, 0x0A,0,1,0,4,  9,0,1, 0x35,6, 0x19,0x11,0x1F, 0x19,0x12,3,  9,0,4, 0x35,12, 0x35,3, 0x19,1,0, 0x35,5, 0x19,0,3, 8,RFOURS,  9,0,5, 0x35,3, 0x19,0x10,2,  9,0,9, 0x35,8, 0x35,6, 0x19,0x11,0x1E, 9,1,7,  9,1,0, 0x25,8,'s','i','l','d','e','n','O','S',  9,3,1, 8,0,  9,3,0x11, 9,0,0x20 } } };      /* calls: version 1.7, and mSBC is known (0x20) */
static int sdp_size(const u8 *p) { return p[0] == 0x35 || p[0] == 0x25 ? 2 + p[1] : p[0] == 0x19 || p[0] == 9 ? 3 : p[0] == 0x0A ? 5 : p[0] == 8 ? 2 : 1; }
static int sdp_attrs(int k, const u8 *o, const u8 *e, u8 *out) {     /* those of record k that o to e asks for, as a list */
    const u8 *p = rec_[k].d, *end = p + rec_[k].n, *x; int m = 2; while (p + 3 < end) { int id = p[1] << 8 | p[2], l = 3 + sdp_size(p + 3), yes = 0; for (x = o; x < e; ) { if (*x == 9 && x + 3 <= e) { yes |= (x[1] << 8 | x[2]) == id; x += 3; } else if (*x == 0x0A && x + 5 <= e) { yes |= id >= (x[1] << 8 | x[2]) && id <= (x[3] << 8 | x[4]); x += 5; } else break; } if (yes) memcpy(out + m, p, l), m += l; p += l; } out[0] = 0x35; out[1] = (u8)(m - 2); return m;
}
static void sdp_serve(Con *c, Ch *h, const u8 *d, int n) {
    u8 b[340], all[420]; int ours[RECS], recs = c->b && c->b->mic ? RECS : RECS - 1, k, i, o, e, m, was = 0, most, left; if (n < 7) return; b[1] = d[1]; b[2] = d[2]; for (k = 0; k < RECS; k++) ours[k] = k < recs;
    if (d[0] == 2 || d[0] == 6) { if (d[5] == 0x35) e = 7 + d[6], o = 7; else if (d[5] == 0x36 && n > 8) e = 8 + (d[6] << 8 | d[7]), o = 8; else return; if (e > n) return;
        while (o < e) { int l = d[o] == 0x19 ? 2 : d[o] == 0x1A ? 4 : d[o] == 0x1C ? 16 : 0, u; if (!l || o + 1 + l > e) return; u = l == 2 ? d[o + 1] << 8 | d[o + 2] : d[o + 3] << 8 | d[o + 4]; for (k = 0; k < RECS; k++) { for (i = 0; i < 7 && rec_[k].uuid[i] != u; i++); if (i == 7 || !u) ours[k] = 0; } o += 1 + l; } }
    else if (d[0] == 4 && n > 11) { for (k = 0; k < recs; k++) ours[k] = !d[5] && d[6] == 1 && !d[7] && d[8] == k + 1; o = 9; } else { b[0] = 1; b[3] = 0; b[4] = 2; b[5] = 0; b[6] = 3; frame(c, h->rcid, b, 7); return; }
    if (d[0] == 2) { m = 9; for (k = i = 0; k < RECS; k++) if (ours[k]) b[m] = 0, b[m + 1] = 1, b[m + 2] = 0, b[m + 3] = (u8)(k + 1), m += 4, i++; b[5] = b[7] = 0; b[6] = b[8] = (u8)i; }
    else {      /* the answer may be longer than they take at once: then they ask for the rest, with the number that stands at the end */
        if (o + 4 > n) return; most = d[o] << 8 | d[o + 1]; o += 2; if (d[o] == 0x35) e = o + 2 + d[o + 1], o += 2; else if (d[o] == 0x36 && o + 3 <= n) e = o + 3 + (d[o + 1] << 8 | d[o + 2]), o += 3; else return; if (e >= n) return; if (d[e] == 2 && e + 2 < n) was = d[e + 1] << 8 | d[e + 2];
        if (d[0] == 6) { m = 3; for (k = 0; k < RECS; k++) if (ours[k]) m += sdp_attrs(k, d + o, d + e, all + m); all[0] = 0x36; all[1] = (u8)((m - 3) >> 8); all[2] = (u8)(m - 3); if (m < 259) { memmove(all + 2, all + 3, m - 3); all[0] = 0x35; all[1] = (u8)(m - 3); m--; } } else { all[0] = 0x35; all[1] = 0; m = 2; for (k = 0; k < RECS; k++) if (ours[k]) m = sdp_attrs(k, d + o, d + e, all); }
        if (was > m) return; left = m - was; if (most > h->mtu - 12) most = h->mtu - 12; if (most > 250) most = 250; if (most < 7) most = 7; i = left > most ? most : left; b[5] = 0; b[6] = (u8)i; memcpy(b + 7, all + was, i); m = 7 + i; if (i < left) { b[m++] = 2; b[m++] = (u8)((was + i) >> 8); b[m++] = (u8)(was + i); b[0] = (u8)(d[0] + 1); b[3] = 0; b[4] = (u8)(m - 5); frame(c, h->rcid, b, m); return; } }
    b[m++] = 0; b[0] = (u8)(d[0] + 1); b[3] = 0; b[4] = (u8)(m - 5); frame(c, h->rcid, b, m);
}

/* ---- the buttons on the headphones and their volume: AVRCP 1.6 over AVCTP 1.4 (channel 0x17). They say how loud they are when somebody turns the wheel, and we tell them when it is changed here. Only after they have
 * said yes to a volume of ours do they get the sound at full level: until then it is made quieter here, so nothing can be suddenly loud ---- */
void audio_far(int on), audio_far_now(int v), audio_button(int b); int audio_far_want(void); static struct { int label, asked, open, vol, can, buttons; u64 at; } av;      /* open: volumes that they have not answered yet */
static Ch *av_ch(Con *c) { Ch *h = c->actl ? ch_l(c, c->actl) : 0; return h && h->psm == 0x17 ? h : 0; }
static void av_out(Con *c, int answer, int label, const u8 *d, int n) { u8 b[40]; Ch *h = av_ch(c); if (!h || h->st != 3 || n > 36) return; b[0] = (u8)(label << 4 | (answer ? 2 : 0)); b[1] = 0x11; b[2] = 0x0E; memcpy(b + 3, d, n); frame(c, h->rcid, b, n + 3); }
static void av_say(Con *c, int type, int pdu, const u8 *d, int n) { u8 b[20]; static const u8 hd[] = { 0, 0x48, 0, 0, 0x19, 0x58, 0, 0, 0, 0 }; memcpy(b, hd, 10); b[0] = (u8)type; b[6] = (u8)pdu; b[9] = (u8)n; if (n) memcpy(b + 10, d, n); av.label = (av.label + 1) & 15; av_out(c, 0, av.label, b, 10 + n); }
static void av_watch(Con *c) { static const u8 d[] = { 0x0D, 0, 0, 0, 0 }; av_say(c, 3, 0x31, d, 5); }      /* tell us when the volume changes */
static void av_send(Con *c, int v) { u8 b = (u8)((v * 127 + 50) / 100); av.open++; av_say(c, 0, 0x50, &b, 1); }
static void talk_volume(int v), talk_gone(Con *c); static void bt_volume_far(int *far, int *v) { *far = av.can == 2; *v = audio_far_want(); }
void bt_volume(int v) { if (hs.c && av.can) av_send(hs.c, v); talk_volume(v); }
static void av_heard(int v) { v = ((v & 127) * 100 + 63) / 127; av.vol = v; if (av.open <= 0) audio_far_now(v); }
static void avctp_in(Con *c, Ch *h, const u8 *p, int n) {
    u8 b[36]; int l, pdu; (void)h; if (n < 6 || p[0] >> 2 & 3) return; l = p[0] >> 4; if (p[1] != 0x11 || p[2] != 0x0E) { if (!(p[0] & 2)) { b[0] = (u8)(p[0] | 3); b[1] = p[1]; b[2] = p[2]; if ((h = av_ch(c))) frame(c, h->rcid, b, 3); } return; }
    { int answer = p[0] >> 1 & 1; p += 3; n -= 3; if (n > 30) n = 30; memcpy(b, p, n);
    if (answer) { if (n < 10 || p[2] || p[3] || p[4] != 0x19 || p[5] != 0x58) return; pdu = p[6]; if (pdu == 0x31 && n > 11 && p[10] == 0x0D && (p[0] == 0x0F || p[0] == 0x0D)) { if (p[0] == 0x0D) { av_heard(p[11]); av_watch(c); } else if (!av.can) { av.can = 1; av_send(c, audio_far_want()); } } else if (pdu == 0x50) { if (av.open > 0) av.open--; if (n <= 10 || p[0] != 9) return; if (av.can == 1) audio_far(1), klog("bluetooth: the headphones set the volume themselves\n"), av.can = 2; av_heard(p[10]); } return; }
    if (n >= 5 && p[2] == 0x7C) { int k = p[3] & 127, down = !(p[3] & 128), ok = k == 0x44 || k == 0x46 || k == 0x45 || k == 0x41 || k == 0x42; b[0] = ok ? 9 : 8; av_out(c, 1, l, b, n); if (ok && down) { av.buttons++; klog("bluetooth: button %02x\n", k); if (k == 0x41 || k == 0x42) { Key q; int audio_key(Key); memset(&q, 0, sizeof q); q.key = k == 0x41 ? K_VOLUP : K_VOLDOWN; audio_key(q); } else audio_button(k == 0x44 ? 2 : k == 0x46 ? 3 : 4); } return; }
    if (p[2] == 0x30 && n >= 5) { static const u8 u[] = { 0x0C, 0xFF, 0x30, 7, 0x48, 0, 0x19, 0x58 }; av_out(c, 1, l, u, 8); return; } if (p[2] == 0x31 && n >= 5) { static const u8 u[] = { 0x0C, 0xFF, 0x31, 7, 0x48, 0xFF, 0xFF, 0xFF }; av_out(c, 1, l, u, 8); return; }
    if (p[2] || n < 10 || p[3] || p[4] != 0x19 || p[5] != 0x58) { b[0] = 8; av_out(c, 1, l, b, n); return; } pdu = p[6]; b[7] = b[8] = 0;
    if (pdu == 0x10 && n > 10 && p[10] == 2) { b[0] = 0x0C; b[9] = 5; b[10] = 2; b[11] = 1; b[12] = 0; b[13] = 0x19; b[14] = 0x58; n = 15; } else if (pdu == 0x10 && n > 10 && p[10] == 3) { b[0] = 0x0C; b[9] = 3; b[10] = 3; b[11] = 1; b[12] = 1; n = 13; }      /* only: does it play */
    else if (pdu == 0x31 && n > 10 && p[10] == 1) { b[0] = 0x0F; b[9] = 2; b[10] = 1; b[11] = (u8)(audio_aired() ? 1 : 2); n = 12; } else if (pdu == 0x30) { b[0] = 0x0C; b[9] = 9; memset(b + 10, 0xFF, 8); b[18] = (u8)(audio_aired() ? 1 : 2); n = 19; }
    else { b[0] = 0x0A; b[9] = 1; b[10] = 0; n = 11; } av_out(c, 1, l, b, n); }
}
/* from bt_feed(): the channel, when they have not opened it themselves within a second */
static void av_tick(Con *c) { Ch *h = av_ch(c); if (av.asked == 2) { if (!h) { audio_far(0); memset(&av, 0, sizeof av); av.asked = 1; c->actl = 0; } return; } if (!av.at) av.at = ticks_ms() + 1200; if (!h) c->actl = 0; if (h && h->st == 3) { av.asked = 2; av_watch(c); return; } if (!av.asked && ticks_ms() > av.at && !job) { av.asked = 1; if (!h && (h = ch_ask(c, 0x17))) c->actl = h->lcid; } }
/* The first channel, over which everything is agreed on. They may ask for it at the same moment, let us wait while they ask somebody, or refuse because the line was not safe yet or a telephone has them: so it is tried for a while, and
 * what stood in the way is told */
static int hs_channel(Con *c) {
    Ch *h; int turn, st = 0, over = 0; u64 t = ticks_ms(); c->res = c->pend = 0;
    for (turn = 0; turn < 4 && c->on && !over; turn++) {
        if (!ch_l(c, c->asig)) { if ((h = ch_ask(c, 0x19))) c->asig = h->lcid; } c->res = 0; WAIT(!c->on || !(h = ch_l(c, c->asig)) || h->st == 3 || c->pend, 5000) if (c->on && c->pend) { WAIT(!c->on || !(h = ch_l(c, c->asig)) || h->st == 3, 20000) }
        if (!c->on || cancel_ || quit_) break; if ((h = ch_l(c, c->asig)) && h->st == 3) { if (turn) klog("bluetooth: the channel for sound is open, try %d, after %d ms\n", turn + 1, (int)(ticks_ms() - t)); return 1; }
        if (h) { st = h->st; klog("bluetooth: no answer about the channel for sound (%d), try %d, data in %u, out %u, arrived %u\n", st, turn + 1, din_, dout_, ddone_); over = turn > 0; if (st > 1) ch_shut(c, h); else h->psm |= LEFT; c->asig = 0; }
        if (c->enc <= 0 && !lock_old(c, 8000)) return 0; WAIT(!c->on || ch_l(c, c->asig), 700 + turn * 700) }
    if (!c->on) snprintf(why, sizeof why, "%s (%x) when it was asked for its channel for sound", text_of(c->cut)[0] ? text_of(c->cut) : "the connection ended", c->cut); else if (!din_) strcpy(why, "no data at all comes from the Bluetooth chip. What log bluetooth shows would help to repair that"); else if (c->res) snprintf(why, sizeof why, "it refuses its channel for sound (%d, %s). Is a phone or another PC using it?", c->res, refusal(c->res)); else if (c->pend) strcpy(why, "it lets us wait for its channel for sound. Is a phone or another PC using it?"); else snprintf(why, sizeof why, "it does not open its channel for sound (no answer, %d)", st); return 0;
}
/* wait: they have called us, and may want to do all of it themselves */
static int hs_join(Con *c, int wait) {
    Ch *h; u8 b[16]; int i, n; const u8 *q; if (hs.c && hs.c != c) { strcpy(why, "other headphones are connected"); return 0; } if (hs.c != c) memset(&hs, 0, sizeof hs), memset(&av, 0, sizeof av), hs.c = c;
    WAIT(!c->on || hs.state, wait ? 2500 : 300) if (!hs_channel(c)) return 0;
    if (!hs.state) {
        u8 seps[40]; int ns; if (!hs_ask(c, 1, 0, 0)) { strcpy(why, "it does not say what it can play"); return 0; } ns = hs.nr - 2; if (ns > 40) ns = 40; memcpy(seps, hs.r + 2, ns);
        for (i = 0; i + 1 < ns && !hs.state; i += 2) { if (seps[i] & 2 || seps[i + 1] >> 4 || !(seps[i + 1] & 8)) continue; b[0] = seps[i] & 0xFC; if (!hs_ask(c, 2, b, 1) || !(q = codec_of(hs.r + 2, hs.nr - 2)) || !hs_conf(q)) continue; hs.seid = seps[i] >> 2; b[0] = (u8)(hs.seid << 2); b[1] = 1 << 2; b[2] = 1; b[3] = 0; b[4] = 7; b[5] = 6; b[6] = b[7] = 0; memcpy(b + 8, hs.conf, 4); if (hs_ask(c, 3, b, 12)) hs.state = H_AGREED; }
        if (!hs.state) { strcpy(why, c->on ? "it does not take the sound that sildenOS makes" : "it hung up"); return 0; }
    }
    if (hs.theirs) { WAIT(!c->on || (hs.state >= H_OPEN && (h = ch_l(c, c->amed)) && h->st == 3), 4000) }
    if (c->on && hs.state == H_AGREED) { b[0] = (u8)(hs.seid << 2); if (!hs_ask(c, 6, b, 1)) { strcpy(why, "it does not open the way for the sound"); return 0; } if (hs.state == H_AGREED) hs.state = H_OPEN; }
    if (c->on && !ch_l(c, c->amed)) { if ((h = ch_ask(c, 0x19))) c->amed = h->lcid; } WAIT(!c->on || !(h = ch_l(c, c->amed)) || h->st == 3, 8000) h = ch_l(c, c->amed); if (!c->on || !h || h->st != 3) { strcpy(why, "it does not open the way for the sound"); return 0; }
    n = (h->mtu < 900 ? h->mtu : 900) - 13; hs.per = n / sbc_length(hs.pool); if (hs.per > 5) hs.per = 5; if (hs.per < 1) { strcpy(why, "its packets are too small"); return 0; } sbc_reset(); klog("bluetooth: sound at %d Hz, bitpool %d, %d in a packet\n", hs.hz, hs.pool, hs.per); audio_air(1); return 1;
}
static void bt_call(int n);
static void hs_gone(Con *c, int reason) { talk_gone(c); if (hs.c != c) return; hs.c = 0; hs.state = H_NONE; audio_air(0); audio_far(0); memset(&av, 0, sizeof av); if (c->b && reason == 8) bt_call(4); }
/* as often as anything happens: what is to be heard now goes on its way */
enum { J_START = 1, J_PAIR, J_KNOCK, J_IN, J_LOOK, J_OFF, J_JOIN, J_RENEW, J_REST, J_HANDS, J_TALK, J_HUSH }; static Con *jc; static void begin(int j);
#include "bthands.h"
void bt_feed(void) {
    static i16 pcm[5 * 160 * 2 + 8], one[256]; static u8 b[1000]; static int in; Con *c = hs.c; Ch *h; int i, k, r, n, fill, went = 0; u8 s[1]; if (!thread_id()) talk_blank(); if (tk.hold && !in && !thread_id()) { in = 1; if (c && c->ready && !job) av_tick(c); talk_feed(); in = 0; return; } if (!c || in || thread_id() || !c->ready || hs.state < H_OPEN || !(h = ch_l(c, c->amed)) || h->st != 3) return; in = 1; av_tick(c); s[0] = (u8)(hs.seid << 2);
    if (audio_aired()) { hs.quiet = 0; if (hs.state == H_OPEN && ticks_ms() - hs.asked > (!hs.starts ? 300 : hs.refused ? 2000 : 4000)) {
            if (hs.starts && !hs.refused && hs.slow++ < 3) klog("bluetooth: no answer to \"start\", question %d\n", hs.starts);
            if ((hs.refused >= 3 || hs.slow >= 3) && !hs.renewed && !job) { hs.renewed = 1; hs_say(c, 10, s, 1); if ((h = ch_l(c, c->amed))) ch_shut(c, h); c->amed = 0; hs.state = H_NONE; hs.theirs = hs.refused = hs.slow = 0; klog("bluetooth: the way for the sound is made anew\n"); jc = c; begin(J_RENEW); pump(); in = 0; return; }
            hs.asked = ticks_ms(); hs.at = -1; hs.starts++; hs_say(c, 7, s, 1); went = 1; } } else if (hs.state == H_PLAYS) { if (!hs.quiet) hs.quiet = ticks_ms(); if (ticks_ms() - hs.quiet > 5000 && ticks_ms() - hs.asked > 1000) { hs.asked = ticks_ms(); hs_say(c, 9, s, 1); went = 1; } }
    if (hs.state == H_PLAYS) for (;;) {
        fill = (qa_w - qa_r + QOUT) % QOUT; if (fill > 6) { hs.late++; break; } n = 128 * hs.per; if (hs.hz == 48000) k = n; else k = n * 160 / 147 + 2; r = audio_take(&hs.at, pcm, k); if (r < 0) { hs.skipped++; continue; } if (!r) break;
        b[0] = 0x80; b[1] = 0x60; b[2] = (u8)(hs.seq >> 8); b[3] = (u8)hs.seq++; b[4] = (u8)(hs.stamp >> 24); b[5] = (u8)(hs.stamp >> 16); b[6] = (u8)(hs.stamp >> 8); b[7] = (u8)hs.stamp; b[8] = b[9] = b[10] = 0; b[11] = 1; b[12] = (u8)hs.per; hs.stamp += n; k = 13;
        for (i = 0; i < hs.per; i++) { i16 *p = pcm + i * 256; if (hs.hz != 48000) { int j; for (j = 0; j < 128; j++) { int w = (int)hs.part, f = (int)((hs.part - w) * 32768); i16 *q = pcm + w * 2; one[j * 2] = (i16)(q[0] + ((q[2] - q[0]) * f >> 15)); one[j * 2 + 1] = (i16)(q[1] + ((q[3] - q[1]) * f >> 15)); hs.part += 160. / 147; } p = one; } k += sbc_frame(p, hs.hz, hs.pool, b + k); }
        if (hs.hz == 48000) hs.at += n; else { int w = (int)hs.part; hs.at += w; hs.part -= w; } frame(c, h->rcid, b, k); hs.sent++; went = 1; if (hs.sent % 64 == 0 && !pumping) pump(); }
    if (went) pump(); in = 0;
}
static void hs_line(void) { printf(", sound at %d Hz, bitpool %d, %d in a packet, %u sent, %d gaps, %d waits%s", hs.hz, hs.pool, hs.per, hs.sent, hs.skipped, hs.late, hs.state == H_PLAYS ? ", plays" : audio_aired() ? ", asked to start" : ", rests"); if (hs.starts) printf(", asked %d times", hs.starts); if (hs.refused || hs.code) printf(", %d refusals (%02x)", hs.refused, hs.code); if (av.can == 2) printf(", volume %d set by them", av.vol); if (av.buttons) printf(", %d buttons", av.buttons); }

/* ---- jobs: things that take a while, one after the other ---- */
/* J_... are above bt_feed() */ static Near target; static int scanning_, job_ok;
static void scan(int how) {                                                /* 0 off, 1 for what is paired, now and then, 2 for everything */
    u8 b[7]; if (scanning_ == how) return; b[0] = 0; b[1] = 0; if (scanning_) cmd(0x200C, b, 2); scanning_ = 0; if (!how) return; memset(b, 0, 7); b[0] = how == 2; w16(b + 1, how == 2 ? 96 : 240); w16(b + 3, how == 2 ? 48 : 48); if (cmd(0x200B, b, 7)) return; b[0] = 1; b[1] = 0; if (!cmd(0x200C, b, 2)) scanning_ = how;
}
static void step_(int p) { percent = p; }
static int start_(void) {
    static const u8 mask[8] = { 0xFF, 0xFF, 0xFB, 0xFF, 0x07, 0xF8, 0xBF, 0x3D }, le[8] = { 0x1F, 0, 0, 0, 0, 0, 0, 0 }; u8 b[250]; int s, i; u64 t = ticks_ms(); if (up) return 1; percent = 0; why[0] = 0; quit_ = 0; din_ = dout_ = ddone_ = dbad_ = 0; done_at = 0; auth_st = 0; found_ = 0;
    { int busy; if (!btusb_open(seen_, sizeof seen_, &busy)) { strcpy(why, busy ? "unplug dock and USB devices, then look again" : "no Bluetooth chip found"); return 0; } } qi_w = qi_r = qc_w = qc_r = qa_w = qa_r = pn[0] = pn[1] = 0; credit = 1; pumping = 0; scanning_ = 0; memset(con, 0, sizeof con);
    found_ = 1; if (!btusb_listen(1) || !btusb_ready(step_)) { snprintf(why, sizeof why, "%s", btusb_why); btusb_close(); return 0; } qi_r = qi_w; pn[0] = pn[1] = 0; fib_doing("the Bluetooth chip is set up");
    for (i = 0; i < 3 && (s = cmd(0x0C03, 0, 0)); i++); if (s) { snprintf(why, sizeof why, "the chip does not answer (%x)", s); btusb_close(); return 0; }
    if (cmd(0x1009, 0, 0) || nret < 7) goto bad; memcpy(me, ret + 1, 6); if (cmd(0x1005, 0, 0) || nret < 8) goto bad; len_ = r16(ret + 1); room = r16(ret + 4); sco_len = ret[3]; sco_n = r16(ret + 6); shared_ = 1; lelen = 0; leroom = 0;
    cmd(0x0C01, mask, 8); b[0] = 1; b[1] = 0; if (!cmd(0x0C6D, b, 2) && !cmd(0x2002, 0, 0) && nret >= 4 && r16(ret + 1)) { lelen = r16(ret + 1); leroom = ret[3]; shared_ = 0; } cmd(0x2001, le, 8);
    cmd1(0x0C56, 1); cmd1(0x0C45, 2); b[0] = 0x0C; b[1] = 1; b[2] = 0; cmd(0x0C24, b, 3); memset(b, 0, 248); strcpy((char *)b, "sildenOS"); cmd(0x0C13, b, 248); w16(b, 5); cmd(0x080F, b, 2); cmd1(0x0C1A, bonds() ? 2 : 0); up = 1; bt_call(2); { const char *at; int h = fib_held(&at); klog("bluetooth: on after %d ms, data %d x %d, low energy %d x %d; nothing else was held up for longer than %d ms (%s)\n", (int)(ticks_ms() - t), len_, room, lelen, leroom, h, at); } return 1;
bad: strcpy(why, "the chip does not say what it can do"); btusb_close(); return 0;
}
static void stop_(void) { int i; for (i = 0; i < CONS; i++) if (con[i].on) gone(&con[i], 0x16); if (up) { cmd(0x0C03, 0, 0); btusb_close(); } up = scanning_ = 0; for (i = 0; i < CONS; i++) if (con[i].on) gone(&con[i], 0x16); }      /* twice: one may have come while the chip was being told to stop */
static int call_(Bond *b); static void bt_call(int n);
static Bond *place(const u8 *a, int le) { int i; Bond *b = bond_of(a, le); if (b) return b; for (i = 0; i < BONDS && bond[i].have; i++); return i < BONDS ? &bond[i] : 0; }
static int le_join(const u8 *a, int at, int ms) { u8 b[25]; int s; memset(b, 0, 25); w16(b, 96); w16(b + 2, 96); b[5] = (u8)at; memcpy(b + 6, a, 6); w16(b + 13, 6); w16(b + 15, 12); w16(b + 19, 400); auth_done = 0; con_st = 0x3E; scan(0); if ((s = cmd(0x200D, b, 25))) { con_st = s; return 0; } WAIT(auth_done & 1, ms) if (!(auth_done & 1)) { cmd(0x200E, 0, 0); WAIT(auth_done & 1, 2000) if (con_a(a, 1)) return 1; con_st = 4; return 0; } return !con_st; }
static int pair_(void) {
    static Bond nb; Near *f = &target; Bond *b; Con *c; u8 q[16]; int k; memset(&nb, 0, sizeof nb); why[0] = 0; show_ = 0; auth_done = 0; if (!place(f->addr, f->le)) { strcpy(why, "eight devices are paired already; remove one first"); return 0; } if ((c = con_a(f->addr, f->le))) { drop(c, 0x13); WAIT(!c->on, 3000) } nb.snd = !f->le && f->kind == 4;
    pairing = f; if (f->le) { for (k = 0; k < 2 && !cancel_ && !le_join(f->addr, f->le - 1, 15000); k++); c = con_a(f->addr, 1); if (!c) { snprintf(why, sizeof why, "%s", text_of(con_st)); goto no; } if (!smp(c, f, &nb)) goto no; snprintf(nb.name, 40, "%s", f->name[0] ? f->name : f->kind == 2 ? "mouse" : "keyboard"); show_ = 3; if (!gatt(c, &nb)) goto no; }
    else { memcpy(q, f->addr, 6); w16(q + 6, 0xCC18); q[8] = (u8)f->psr; q[9] = 0; w16(q + 10, f->clk | 0x8000); q[12] = 1; con_st = 4; if (!(k = cmd(0x0405, q, 13))) { WAIT(auth_done & 1, 12000) } else con_st = k; c = con_a(f->addr, 0); if (!c) { post(0x0408, f->addr, 6); snprintf(why, sizeof why, "%s", text_of(con_st)); goto no; } if (nb.snd) c->b = &nb; if (!lock_old(c, 90000)) goto no; if (!(auth_done & 8)) { strcpy(why, "it does not keep a key"); goto no; }
        memcpy(nb.addr, f->addr, 6); memcpy(nb.key, bt_newkey, 16); nb.ktype = bt_newkey[16]; snprintf(nb.name, 40, "%s", f->name[0] ? f->name : f->kind == 4 ? "headphones" : f->kind == 2 ? "mouse" : "keyboard"); show_ = 3;
        if (nb.snd) {                                                         /* the key is good, whatever comes now: so they stay paired, and can be called again */
            if (!(b = place(nb.addr, 0))) goto no; for (k = 0; nb.name[k]; k++) if (nb.name[k] == '\n' || nb.name[k] == 1) nb.name[k] = '?'; nb.have = 1; *b = nb; c->b = b; pairing = 0; cmd1(0x0C1A, 2); save(); klog("bluetooth: %s is paired\n", b->name); if (hs_join(c, 0)) { c->ready = 1; return 1; }
            klog("bluetooth: %s: %s\n", b->name, why); k = strstr(why, "does not take") != 0; if (c->on) { drop(c, 0x13); WAIT(!c->on, 3000) } if (k) { b->have = 0; save(); return 0; } if (cancel_) return 0; klog("bluetooth: once more from the start\n"); WAIT(0, 1500) if (call_(b) == 1) return 1; if (!cancel_) bt_call(2); return 0; }
        else { if (!sdp(c, &nb)) goto no; c->b = &nb; if (!channels(c, 0)) goto no; } }
    b = place(nb.addr, nb.le); if (!b) goto no; nb.have = 1; for (k = 0; nb.name[k]; k++) if (nb.name[k] == '\n' || nb.name[k] == 1) nb.name[k] = '?'; *b = nb; if (!begin_hid(c, b)) { b->have = 0; goto no; } pairing = 0; cmd1(0x0C1A, 2); save(); klog("bluetooth: %s is paired\n", b->name); return 1;
no: if (c && c->on) { c->b = 0; drop(c, 0x13); WAIT(!c->on, 3000) } pairing = 0; return 0;
}
static void knock(void) {                                                  /* a paired one has woken up */
    Bond *b = knocks; Con *c; int r; if (!b || !b->have) return; if (!le_join(knock_at, knock_at[6], 3000) || !(c = con_a(knock_at, 1))) { b->not_before = ticks_ms() + 500; return; } c->b = b; r = encrypt(c, b->rnd, b->ediv, b->key);
    if (r == 1 && begin_hid(c, b)) { klog("bluetooth: %s is there, every %d x 1.25 ms\n", b->name, c->interval); return; } if (r == -6) notify(C_GW, "bluetooth window", "Bluetooth", "%s has forgotten this PC. Pair it again", b->name); klog("bluetooth: %s does not get in (%x)\n", b->name, -r); b->not_before = ticks_ms() + (r == -6 ? 60000 : 5000); if (c->on) drop(c, 0x13);
}
static void in_(void) { Con *c = jc; if (!c->on || !c->b) return; if (lock_old(c, 10000) && (c->b->snd ? hs_join(c, 1) && (c->ready = 1) : channels(c, 2500) && begin_hid(c, c->b))) klog("bluetooth: %s is there\n", c->b->name); else { klog("bluetooth: %s does not get in: %s\n", c->b ? c->b->name : "?", why); c->b = 0; if (c->on) drop(c, 0x13); } }      /* c->on: jc may be another by now */
/* headphones that are paired: we call them, for many do not come by themselves */
static Bond *jb; static int calls_; static u64 call_at; static void bt_call(int n) { calls_ = n; call_at = ticks_ms() + 2000; }
static int call_(Bond *b) {                                               /* 1: there. 0: it does not come. -1: it came, but did not get in */
    Con *c = con_a(b->addr, 0); u8 q[13]; int k; why[0] = 0; if (c) { if (!c->ready) c->b = b, jc = c, in_(); return c->on && c->ready ? 1 : -1; } memcpy(q, b->addr, 6); w16(q + 6, 0xCC18); q[8] = 1; q[9] = q[10] = q[11] = 0; q[12] = 1; auth_done = 0; con_st = 4;
    if (!(k = cmd(0x0405, q, 13))) { WAIT(auth_done & 1 || con_a(b->addr, 0), 7000) } else con_st = k; if (!(c = con_a(b->addr, 0))) { if (!(auth_done & 1)) post(0x0408, b->addr, 6); strcpy(why, con_st == 4 ? "it does not answer. Is it on, and not busy with a phone?" : text_of(con_st)); return 0; } c->b = b; jc = c; in_(); return c->on && c->ready ? 1 : -1;
}
static int join_(void) { Con *c; int r = call_(jb); if (r >= 0 || cancel_ || auth_st == 6) return r == 1; if ((c = con_a(jb->addr, 0))) { WAIT(!c->on, 3000) } klog("bluetooth: once more from the start\n"); WAIT(0, 1500) return call_(jb) == 1; }
/* what the window (/src/live/bluetooth.wren) shows of it */
static int result_, asked_, number_, windowed, wish_; static char said_[160]; static void look_(int say);
static void result(int ok, const char *f, ...) { va_list ap; va_start(ap, f); vsnprintf(said_, sizeof said_, f, ap); va_end(ap); result_ = ok ? 1 : 2; if (strcmp(win_name(), "bluetooth") && !cancel_) notify(ok ? C_OK : C_BAD, "bluetooth window", "Bluetooth", "%s", said_); }
static void first(void) { strcpy(state_, "trying"); fib_doing("a note for the next start"); save(); fib_yield(); starting = 1; job_ok = start_(); starting = 0; state_[0] = 0; if (job_ok) chip_ = 1; else if (!found_) chip_ = 0; fib_doing("a note for the next start"); save(); fib_yield(); fib_doing("Bluetooth"); if (!job_ok) { klog("bluetooth: %s. %s\n", why, seen_); next_try = ticks_ms() + 600000; } }
static void work(void *a) {
    const char *n;
    if (job == J_LOOK) { if (!up) first(); if (up) { look_(0); if (!cancel_ && !nnear) result(0, "Nothing found. Is the light on the device blinking?"); } if (wish_) wish_ = cancel_ = show_ = 0, job = J_PAIR; } n = target.name[0] ? target.name : "It";
    if (job == J_START) first(); else if (job == J_PAIR) { number_ = 0; job_ok = pair_(); number_ = asked_ = 0; if (job_ok) result(1, "%s is connected. It comes back by itself from now on", n); else if (cancel_) result(0, "Stopped"), result_ = 3; else result(0, "%s: %s", target.name[0] ? n : "That did not work", why[0] ? why : "no reason given"); }
    else if (job == J_OFF) { stop_(); on_ = 0; save(); } else if (job == J_KNOCK) { knock(); knocks = 0; } else if (job == J_IN) in_(); else if (job >= J_HANDS) talk_work(job); else if (job == J_RENEW) { if (jc && jc->on && hs.c == jc && !hs_join(jc, 0)) klog("bluetooth: that did not work: %s\n", why); hs.asked = 0; hs.starts = 0; } else if (job == J_JOIN) { job_ok = join_(); if (windowed) result(job_ok, job_ok ? "%s: connected" : "%s: %s", jb->name, why[0] ? why : "that did not work"); } job = 0; cancel_ = 0;
}
static void died(void *a) { cancel_ = asked_ = adding = wish_ = 0; job = starting = pumping = 0; pairing = 0; knocks = 0; want_op = 0; next_try = ticks_ms() + 60000; }
static void begin(int j) { Fib *f; job_ok = 0; job = j; f = fib_go(work, 0); if (f) fib_dead(f, died); else work(0); }
/* An MT7902 is one chip for both, and often does not answer when Wi-Fi's program is to be loaded. With Bluetooth on, twelve tries in a row got no answer, and the first one without it did; but it also failed four times just after Bluetooth had been stopped, and
 * worked then with Bluetooth running. So Bluetooth is not the whole reason, which is not known. wifi.c asks for a rest whenever it starts that card, but not for the later tries (gentle). again_: Bluetooth comes back also when nothing is paired */
static int rest_, again_; int fib_run(void);
void bt_rest(int on) {
    u64 end; if (!on) { if (rest_ && again_) next_try = 0; rest_ = 0; return; } rest_ = 1; if (sys.safemode || sys.installer) return;
    for (end = ticks_ms() + 8000; (job || adding) && ticks_ms() < end; ) if (fib_on()) fib_sleep(ticks_ms() + 5); else fib_run(), drowse(1000);
    if (job || adding || !up) return; klog("bluetooth: rests while the Wi-Fi of the same chip is started\n"); job = J_REST; stop_(); job = 0; again_ = 1;
}
/* it is being started, or will be in a moment (nv.c) */
int bt_coming(void) { return on_ && !up && !sys.safemode && !sys.installer && (job == J_START || (!job && (bonds() || again_) && ticks_ms() > next_try)); }
static int pairing_ends(void) { int i; job = pumping = 0; if (pairing) for (i = 0; i < CONS; i++) if (con[i].on && !con[i].ready) drop(&con[i], 0x13); pairing = 0; return 0; }
#ifdef BT_OWN
void xhci_watch(void);
#else
#define xhci_watch()
#endif
void bt_tick(void) {
    static int read_, caps = -1; static u64 at; int i, want = 0; xhci_watch(); if (sys.safemode || sys.installer) return; if (!read_) { if (ticks_ms() < 2500 && !early_) return; read_ = 1; load(); if (!strcmp(state_, "trying")) { state_[0] = 0; on_ = 0; save(); klog("bluetooth: the last start stopped while the chip was started, so it is off now\n"); if (bonds() || chip_) notify(C_GW, "bluetooth window", "Bluetooth", "The last start of the PC stopped while Bluetooth was starting, so it is off now"), printf(T_GW "Bluetooth: the last start stopped while starting the chip; type " T_HI "bluetooth on" T_GW " to try again." T_TEXT "\n"); return; } }
    { static int was = -1; int s = bt_state(); if (s != was) { was = s; redraw(); } } if (!up) { if (early_ && chip_) again_ = 1; early_ = 0; if (!job && on_ && !rest_ && (bonds() || again_) && ticks_ms() > next_try) again_ = 0, begin(J_START); return; } pump(); bt_feed(); if (adding && ticks_ms() > alive + 5000) adding = pairing_ends();      /* the command was stopped with Ctrl+C */
    if (job || adding) return;
    if (btusb_lost()) { klog("bluetooth: the chip is gone\n"); for (i = 0; i < CONS; i++) if (con[i].on) gone(&con[i], 0x16); btusb_close(); up = scanning_ = 0; next_try = ticks_ms() + 5000; return; }
    if (knocks) { begin(J_KNOCK); return; } for (i = 0; i < CONS; i++) if (con[i].on && !con[i].b && con[i].interval >= 0) { con[i].interval = -1; drop(&con[i], 0x13); }      /* came after we had given up */
    for (i = 0; i < CONS; i++) if (con[i].on && !con[i].le && con[i].b && !con[i].ready) { jc = &con[i]; begin(J_IN); return; }
    if (talk_tick()) return;
    if (calls_ > 0 && ticks_ms() > call_at) { calls_--; call_at = ticks_ms() + 25000; { static int from; for (i = 0; i < BONDS; i++) { Bond *q = &bond[(from + i) % BONDS]; if (q->have && q->snd && !q->off) break; } if (i < BONDS) i = (from + i) % BONDS, from = i + 1; } if (i < BONDS && !hs.c) { jb = &bond[i]; windowed = 0; begin(J_JOIN); return; } calls_ = 0; }
    for (i = 0; i < BONDS; i++) if (bond[i].have && bond[i].le && !bond[i].off) { int k; for (k = 0; k < CONS && !(con[k].on && con[k].b == &bond[i]); k++); if (k == CONS) want = 1; }
    if (caps != (kbd_caps != 0)) { caps = kbd_caps != 0; for (i = 0; i < CONS; i++) if (con[i].ready && con[i].hid >= 0 && air_kind(con[i].hid) & 1) { u8 b[4]; if (con[i].le && con[i].b->led) { b[0] = 0x52; w16(b + 1, con[i].b->led); b[3] = caps ? 2 : 0; frame(&con[i], 4, b, 4); } } }
    if (want != scanning_ && ticks_ms() - at > 1000) { at = ticks_ms(); scan(want); }
}
/* Behind the splash screen: a chip that is used is found and gets its program there. Finding it can mean that the firmware has to let go of a USB controller or start one again, and those calls hold up everything until they are done: then
 * better before there is anything to see. The program itself comes in small pieces, and nobody waits for it. A PC without a chip is asked once at most, and a start that did not end is not tried again (state=trying) */
void bt_boot(void) { early_ = 1; bt_tick(); early_ = 0; } int bt_finding(void) { return job == J_START && !found_; }
void bt_halt(void) { if (starting && !up) state_[0] = 0, save(); if (up) { quit_ = 1; btusb_command((const u8 *)"\x03\x0C\x00", 3); btusb_close(); up = 0; } }
/* for the top bar: 0 not in use, 1 on, 2 something is connected */
int bt_state(void) { int i; if (!up) return 0; for (i = 0; i < CONS; i++) if (con[i].ready) return 2; return 1; }

/* ---- the command ---- */
int bt_same(u32 v) { if (fib_on()) { number_ = (int)v; asked_ = 1; WAIT(asked_ != 1, 60000) { int y = asked_ == 2; asked_ = number_ = 0; return y; } } printf("Does it show " T_HI "%06u" T_TEXT "? (y/n) ", v); redraw(); { Key k; alive = ticks_ms() + 60000; for (;;) { k = getkey(-1); if (k.ch == 'y' || k.ch == 'Y') { printf("y\n"); return 1; } if (k.ch == 'n' || k.ch == 'N' || k.key == K_ESC) { printf("n\n"); return 0; } } } }
static int settle(void) { int said = -1; while (job) { if (starting && percent / 10 != said && percent) { said = percent / 10; printf("\r" T_SUB "Starting the chip, %d%% " T_TEXT, percent); redraw(); } getkey(5); } if (said >= 0) printf("\n"); return 1; }
static int ready_(void) { settle(); if (up) return 1; printf(T_SUB "Starting the chip ..." T_TEXT "\n"); redraw(); begin(J_START); settle(); if (!up) { printf(T_BAD "Bluetooth does not start: %s." T_TEXT "\n", why); if (strstr(why, "no Bluetooth")) printf("What was seen: " T_HI "bluetooth report" T_TEXT "\n"); return 0; } return 1; }
static const char *kind_of(int k) { return k == 1 ? "keyboard" : k == 2 ? "mouse" : k == 3 ? "keyboard and mouse" : k == 4 ? "headphones" : "device"; }
static int kind_c(Con *c) { return c->b && c->b->snd ? 4 : c->hid >= 0 ? air_kind(c->hid) : 0; }
static void look_(int say) {                                               /* say: in the terminal; else for the window, in a fiber */
    u8 b[5] = { 0x33, 0x8B, 0x9E, 6, 0 }; int i, k, tries; adding = 1; nnear = 0; scan(2); cmd(0x0401, b, 5); { u64 e = ticks_ms() + 8000; int dots = 0; if (say) printf(T_SUB "Looking around "); while (ticks_ms() < e && !quit_ && !cancel_) { pump(); alive = ticks_ms(); if (!say) { fib_sleep(ticks_ms() + 30); continue; } check_break(); drowse(1000); if ((int)((e - ticks_ms()) / 1000) != dots) { dots = (int)((e - ticks_ms()) / 1000); printf("."); redraw(); } } if (say) printf(T_TEXT "\n"); } cmd(0x0402, 0, 0); scan(0);
    for (i = 0; i < nnear; i++) if (!near_[i].le && near_[i].hid && !near_[i].name[0]) { u8 q[10]; memcpy(q, near_[i].addr, 6); q[6] = (u8)near_[i].psr; q[7] = 0; w16(q + 8, near_[i].clk | 0x8000); auth_done = 0; if (!cmd(0x0419, q, 10)) { WAIT(auth_done & 4, 5000) } }
    for (i = k = 0; i < nnear; i++) if (near_[i].hid) { Near t = near_[k]; near_[k++] = near_[i]; near_[i] = t; } tries = nnear - k; nnear = k; adding = 0; if (tries && say) printf(T_SUB "(%d other devices nearby are neither keyboards nor mice nor headphones)" T_TEXT "\n", tries);
}
static int c_add(void) {
    int i, said = 0; Key k; if (!ready_()) return 1; printf("Switch the keyboard, mouse or headphones to pairing: usually hold its Bluetooth button until a light blinks.\n"); redraw(); look_(1); if (!nnear) { printf("No keyboard, mouse or headphones found. Is its light blinking? Then once more: " T_HI "bluetooth add" T_TEXT "\n"); return 1; }
    for (i = 0; i < nnear && i < 9; i++) printf(T_HI "%d" T_TEXT "  %-32s %s%s\n", i + 1, near_[i].name[0] ? near_[i].name : "(no name)", kind_of(near_[i].kind), bond_of(near_[i].addr, near_[i].le) ? ", paired already" : ""); printf("Which one? (1-%d, Esc: none) ", nnear > 9 ? 9 : nnear); redraw();
    for (;;) { k = getkey(-1); if (k.key == K_ESC || k.ch == 'q' || (k.ctrl && k.ch == 'c')) { printf("\n"); return 0; } if (k.ch >= '1' && k.ch < '1' + (nnear > 9 ? 9 : nnear)) break; } target = near_[k.ch - '1']; printf("%d\nPairing with %s ...\n", (int)(k.ch - '0'), target.name[0] ? target.name : "it"); redraw();
    settle(); show_ = windowed = 0; job = J_PAIR; { int s; adding = 1; s = pair_(); adding = 0; job = 0; job_ok = s; } (void)said;
    if (!job_ok) { printf(T_BAD "That did not work: %s." T_TEXT "\n", why[0] ? why : "no reason given"); return 1; } printf(T_OK "%s is connected." T_TEXT " It comes back by itself from now on.\n", target.name[0] ? target.name : "It"); return 0;
}
/* what is to be typed on the new keyboard is told as soon as it is known */
static void tell_number(void) { if (show_ == 1) { show_ = 0; printf("Type " T_HI "%06u" T_TEXT " on the new keyboard, then Enter there.\n", shown); redraw(); } else if (show_ == 3) { show_ = 0; printf(T_SUB "Paired. Asking what it can do ..." T_TEXT "\n"); redraw(); } else if (show_ == 2) show_ = 0; }
static void forget(int i) { int j; for (j = 0; j < CONS; j++) if (con[j].on && con[j].b == &bond[i]) { drop(&con[j], 0x13); gone(&con[j], 0x16); con[j].b = 0; } klog("bluetooth: %s is forgotten\n", bond[i].name); memset(&bond[i], 0, sizeof bond[i]); save(); }

/* ---- for the window and the settings ---- */
void bt_view(BtView *o) { btusb_name(o->chip, sizeof o->chip); o->on = on_; o->up = up; o->job = job == J_LOOK && !starting ? BT_LOOKS : job == J_PAIR || asked_ ? BT_PAIRS : job == J_OFF ? BT_STOPS : starting ? BT_STARTS : job || adding ? BT_BUSY : 0; o->percent = percent; if (job == J_PAIR && windowed && show_) { if (show_ == 1) number_ = (int)shown; else if (show_ == 3) number_ = 0; o->talks = show_ == 3; show_ = 0; } o->number = number_; o->asked = asked_ == 1; o->why = why; o->result = result_; o->said = said_; o->name = target.name[0] ? target.name : "it"; }
int bt_paired(int i, const char **name, int *kind) { int j, k; for (j = 0; j < BONDS; j++) if (bond[j].have && !i--) { *name = bond[j].name; *kind = bond[j].snd ? 4 : 0; for (k = 0; k < CONS; k++) if (con[k].ready && con[k].b == &bond[j]) { *kind = kind_c(&con[k]); return 2; } return 1; } return 0; }
static Near *near_i(int i) { int j, k; for (j = 0; j < nnear; j++) { Bond *b; if (!near_[j].hid) continue; if ((b = bond_of(near_[j].addr, near_[j].le))) { for (k = 0; k < CONS && !(con[k].ready && con[k].b == b); k++); if (k < CONS) continue; } if (!i--) return &near_[j]; } return 0; }      /* without those that are connected already */
int bt_near(int i, const char **name, int *kind) { Near *f = near_i(i); if (!f) return 0; *name = f->name[0] ? f->name : "(no name yet)"; *kind = f->kind; return bond_of(f->addr, f->le) ? 2 : 1; }
int bt_do(int what, int i) {                                              /* 0: not now */
    int j; if (what == BT_CANCEL) { if (job == J_PAIR || (job == J_LOOK && !starting)) cancel_ = 1; return 1; } if (what == BT_YES || what == BT_NO) { if (asked_ == 1) asked_ = what == BT_YES ? 2 : 3; return 1; }
    if (what == BT_PAIR && job == J_LOOK && !starting && !cancel_) { Near *f = near_i(i); if (f) { target = *f; wish_ = cancel_ = 1; return 1; } return 0; }      /* the search ends, then it goes on with that */
    if (job || adding) return 0; result_ = 0; windowed = 1; if (what == BT_LOOK || what == BT_ON) { on_ = 1; next_try = 0; nnear = 0; begin(what == BT_LOOK ? J_LOOK : J_START); } else if (what == BT_OFF) nnear = 0, begin(J_OFF);
    else if (what == BT_PAIR) { Near *f = near_i(i); if (f) { target = *f; show_ = 0; begin(J_PAIR); return 1; } return 0; } else if (what == BT_JOIN) { for (j = 0; j < BONDS; j++) if (bond[j].have && !i--) { if (!bond[j].snd) return 0; jb = &bond[j]; begin(J_JOIN); return 1; } return 0; } else if (what == BT_FORGET) { for (j = 0; j < BONDS; j++) if (bond[j].have && !i--) { forget(j); return 1; } return 0; } return 1;
}
/* for devices.c: number i of what is paired: its name, what it is (kind_c), and a name that stays. Bits: 1 paired, 2 connected, 4 headphones, 8 switched off */
int bt_device(int i, char *name, char *id, int *kind) { int j, k, r; for (j = 0; j < BONDS; j++) if (bond[j].have && !i--) { Bond *b = &bond[j]; snprintf(name, 40, "%s", b->name); strcpy(id, "bt:"); hexs(b->addr, 6, id + 3); r = 1 | (b->snd ? 4 : 0) | (b->off ? 8 : 0); *kind = b->snd ? 4 : 0; for (k = 0; k < CONS; k++) if (con[k].ready && con[k].b == b) r |= 2, *kind = kind_c(&con[k]); return r; } return 0; }
int bt_switch(int i, int on) { int j, k; for (j = 0; j < BONDS; j++) if (bond[j].have && !i--) { Bond *b = &bond[j]; b->off = !on; b->not_before = 0; save(); klog("bluetooth: %s is switched %s\n", b->name, on ? "on" : "off"); if (on) { if (b->snd) bt_call(1), call_at = ticks_ms(); } else for (k = 0; k < CONS; k++) if (con[k].on && con[k].b == b) drop(&con[k], 0x13); return 1; } return 0; }
int bt_sound(char *name, int n) { if (!hs.c || !hs.c->b) return 0; snprintf(name, n, "%s", hs.c->b->name); return 1; }
int bt_wanted(char *o) { if (strstr(why, "no Bluetooth chip")) { strcpy(o, "no Bluetooth chip that sildenOS knows"); return -1; } return on_; }
int c_bluetooth(int n, char **v) {
    const char *a = n > 1 ? v[1] : ""; int i, k; char s[60]; void usb_ports(void); if (sys.safemode || sys.installer) { printf("Not in safe mode, and not in the installer.\n"); return 1; } bt_tick();
    if (!strcmp(a, "add")) return c_add(); if (!strcmp(a, "window")) { win_open("bluetooth", 0); return 0; }
    if (!strcmp(a, "on")) { on_ = 1; next_try = 0; state_[0] = 0; save(); if (!ready_()) return 1; printf(T_OK "Bluetooth is on." T_TEXT " Pair a keyboard, a mouse or headphones with " T_HI "bluetooth add" T_TEXT "\n"); return 0; }
    if (!strcmp(a, "disconnect")) { k = n > 2 ? atoi(v[2]) : 0; for (i = 0; i < BONDS; i++) { Con *c = 0; int j; if (!bond[i].have || (k && --k)) continue; for (j = 0; j < CONS; j++) if (con[j].ready && con[j].b == &bond[i]) c = &con[j]; if (c && (n > 2 || bond[i].snd)) { calls_ = 0; drop(c, 0x13); printf("%s: disconnected\n", bond[i].name); return 0; } if (n > 2) break; } printf("That one is not connected.\n"); return 1; }
    if (!strcmp(a, "connect")) { k = n > 2 ? atoi(v[2]) : 0; for (i = 0; i < BONDS && !(bond[i].have && (k ? !--k : bond[i].snd)); i++); if (i < BONDS && !bond[i].snd) { printf("%s comes by itself when it is used.\n", bond[i].name); return 1; } if (i < BONDS && bond[i].off) { printf("%s is switched off: " T_HI "devices" T_TEXT "\n", bond[i].name); return 1; } if (i < BONDS && hs.c && hs.c->b != &bond[i]) { drop(hs.c, 0x13); calls_ = 0; WAIT(!hs.c, 3000) } if (i == BONDS) { printf("No headphones are paired: " T_HI "bluetooth add" T_TEXT "\n"); return 1; } if (!ready_()) return 1; jb = &bond[i]; printf("Calling %s ...\n", jb->name); redraw(); windowed = 0; begin(J_JOIN); settle(); if (job_ok) printf(T_OK "%s: connected." T_TEXT "\n", jb->name); else printf(T_BAD "%s: %s" T_TEXT "\n", jb->name, why); return !job_ok; }
    if (!strcmp(a, "off")) { settle(); stop_(); on_ = 0; save(); printf("Bluetooth is off.\n"); return 0; }
    if (!strcmp(a, "remove")) { k = n > 2 ? atoi(v[2]) : 0; for (i = 0; i < BONDS && !(bond[i].have && !--k); i++); if (i == BONDS || n < 3) { printf("usage: bluetooth remove <number>   (the number that \"bluetooth\" shows)\n"); return 1; } settle(); printf("%s is forgotten.\n", bond[i].name); forget(i); return 0; }
    if (*a && strcmp(a, "report")) { printf("usage: bluetooth [add | connect [number] | disconnect [number] | remove <number> | on | off | window | report]\n"); return 1; } btusb_name(s, sizeof s); if (!strcmp(a, "report") && !up) { settle(); if (!up) { printf(T_SUB "Starting the chip ..." T_TEXT "\n"); redraw(); begin(J_START); settle(); } } btusb_name(s, sizeof s);
    printf(T_SUB "chip      " T_TEXT "%s\n", up ? s[0] ? s : "?" : job ? "starting ..." : why[0] ? why : on_ ? "not started: nothing is paired" : "off"); if (up) printf(T_SUB "address   " T_TEXT "%02x:%02x:%02x:%02x:%02x:%02x\n", me[5], me[4], me[3], me[2], me[1], me[0]); if (*a) printf(T_SUB "ports     " T_TEXT "%s\n" T_SUB "lost      " T_TEXT "%u packets, data %u in, %u out, %u arrived, %u refused, %d x %d, low energy %d x %d\n", seen_[0] ? seen_ : "not looked at", lost_, din_, dout_, ddone_, dbad_, len_, room, lelen, leroom); if (*a && up) hands_line(); if (*a) usb_ports();
    for (i = k = 0; i < BONDS; i++) if (bond[i].have) { Con *c = 0; int j; for (j = 0; j < CONS; j++) if (con[j].ready && con[j].b == &bond[i]) c = &con[j]; printf(T_HI "%d" T_TEXT "  %-32s %s%s", ++k, bond[i].name, c ? T_OK "connected" T_TEXT ", " : "not there", c ? kind_of(kind_c(c)) : ""); if (*a && c && bond[i].snd) hs_line(); else if (*a) printf("%s, %d reports%s", bond[i].le ? ", low energy" : "", c && c->hid >= 0 ? air_count(c->hid) : 0, bond[i].le ? bond[i].ktype ? ", newer pairing" : ", older pairing" : ""); printf("\n"); } if (!k) printf("Nothing is paired.\n");
    printf(T_SUB "bluetooth add | connect | disconnect | remove <number> | on | off | report" T_TEXT "\n"); return 0;
}
