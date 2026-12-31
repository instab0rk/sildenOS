/* The microphone of a headset (Hands-Free Profile 1.8), a part of bluetooth.c: sildenOS is what a telephone is for it, the "audio gateway". It has a list of what it can do (SDP), a line of text over a make-believe serial cable (RFCOMM 1.2,
 * which is GSM 07.10) with orders as for a modem (3GPP 27.007), and for the voices a link of their own to the chip (eSCO), whose data comes over other pipes of USB (btusb.c, xhci.c) and is made into samples in btvoice.h.
 * None of it happens before the microphone of that headset is switched on in "devices"; a headset cannot switch it on by itself. And only while a program listens (bt_mic) is there a link for voices: then the music (A2DP) stops, what is played goes
 * to the headset in the quality of a call, and afterwards the music goes on */
#include "btvoice.h"
static void hs_say(Con *c, int id, const u8 *d, int n); static int hs_ask(Con *c, int id, const u8 *d, int n), hs_join(Con *c, int wait); 
enum { AT_MOST = 200 };
static struct { Con *c; int l, init, mux, dl, dlci, mtu, cfc, credit, eaten, stop, pn, nout, nline, over, wrong; char out[900], line[AT_MOST + 4]; } rf;      /* mux, dl: the whole cable, and the line in it: 1 asked for, 2 open, -1 refused. cfc: they count what they take (credits) */
static struct { Con *c; int slc, feat, codecs, acked, events, chan, ver, can, none, tries, lines, power, apple, noted; u64 at; } hf;      /* slc: everything is agreed on. feat: what it can do; codecs: 1 << 1 plain, 1 << 2 mSBC; chan, ver, can: from its list; none: it has no microphone */
static struct { int want, on, hold, h, st, got, step, falls, given_up, alt, gain, hushed; u64 next, since, told, stop_at; i64 at; } tk;      /* hold: the music keeps still. h: the number of the link. step: which way: 0 mSBC, 1 mSBC in small pieces, 2 plain */
static int sco_len, sco_n;

static int is_voice(int h) { return tk.h && h == tk.h; }
static void talk_event(int st, int h, const u8 *a) { (void)a; tk.st = st; if (!st) tk.h = h; tk.got = 1; } static void talk_cut(int h, int reason) { if (!is_voice(h)) return; tk.h = 0; klog("bluetooth: call: the link has ended (%x %s)\n", reason, text_of(reason)); }
static void talk_sorry(const char *t) { notify(C_BAD, "devices window", "Bluetooth", "%s: %s", hs.c && hs.c->b ? hs.c->b->name : "headset", t); }

/* ---- the serial cable ---- */
static int crc8(const u8 *p, int n) { int c = 0xFF, i; while (n--) for (c ^= *p++, i = 0; i < 8; i++) c = c & 1 ? c >> 1 ^ 0xE0 : c >> 1; return 0xFF - c; }
static Ch *rf_ch(void) { Ch *h = rf.c && rf.c->on ? ch_l(rf.c, rf.l) : 0; return h && h->psm == 3 ? h : 0; }
static void rf_out(int dlci, int cr, int ctl, int credits, const void *d, int n) { u8 b[140]; int k = 3; Ch *h = rf_ch(); if (!h || h->st != 3 || n > 127) return; b[0] = (u8)(dlci << 2 | cr << 1 | 1); b[1] = (u8)(ctl | (credits >= 0 ? 0x10 : 0)); b[2] = (u8)(n << 1 | 1); if (credits >= 0) b[k++] = (u8)credits; if (n) memcpy(b + k, d, n); k += n; b[k] = (u8)crc8(b, (ctl & ~0x10) == 0xEF ? 2 : 3); frame(rf.c, h->rcid, b, k + 1); }
static void rf_order(int dlci, int ctl) { rf_out(dlci, rf.init, ctl | 0x10, -1, 0, 0); } static void rf_say(int dlci, int ctl) { rf_out(dlci, !rf.init, ctl | 0x10, -1, 0, 0); }
static void rf_mcc(int type, int order, const u8 *d, int n) { u8 b[127]; if (n > 120) n = 120; b[0] = (u8)(type << 2 | order << 1 | 1); b[1] = (u8)(n << 1 | 1); memcpy(b + 2, d, n); rf_out(0, rf.init, 0xEF, -1, b, n + 2); }
static void rf_modem(void) { u8 b[2]; b[0] = (u8)(rf.dlci << 2 | 3); b[1] = 0x8D; rf_mcc(0x38, 1, b, 2); }
static void rf_new(Con *c, int l, int init) { memset(&rf, 0, sizeof rf); rf.c = c; rf.l = l; rf.init = init; rf.mtu = 127; hf.slc = hf.feat = hf.events = hf.acked = 0; hf.codecs = 2; hf.lines = 0; }
static int rf_welcome(Con *c) { return c->b && c->b->mic && c->enc > 0 && !(rf.c == c && ch_l(c, rf.l) && ch_l(c, rf.l)->psm == 3); } static void rf_came(Con *c, Ch *h) { if (hf.c != c) memset(&hf, 0, sizeof hf), hf.c = c, hf.at = ticks_ms() + 3000; rf_new(c, h->lcid, 0); }      /* it opens its channel by itself */
static void rf_shut(void) { Ch *h = rf_ch(); if (h && h->st == 3) { if (rf.dl == 2) rf_order(rf.dlci, 0x43); if (rf.mux == 2) rf_order(0, 0x43); ch_shut(rf.c, h); } memset(&rf, 0, sizeof rf); hf.slc = 0; }
static void rf_flush(void) { while (rf.nout && rf.dl == 2 && !rf.stop && (!rf.cfc || rf.credit > 0)) { int k = rf.nout > rf.mtu ? rf.mtu : rf.nout; rf_out(rf.dlci, rf.init, 0xEF, -1, rf.out, k); rf.credit--; rf.nout -= k; memmove(rf.out, rf.out + k, rf.nout); } }
static void at_say(const char *f, ...) { char t[200]; int n; va_list a; va_start(a, f); vsnprintf(t, sizeof t, f, a); va_end(a); n = (int)strlen(t); if (hf.lines++ < 80) klog("bluetooth: call  > %s\n", t); if (rf.nout + n + 4 > (int)sizeof rf.out) return; rf.nout += snprintf(rf.out + rf.nout, sizeof rf.out - rf.nout, "\r\n%s\r\n", t); rf_flush(); }

/* ---- the orders of the headset. l: one, without its end ---- */
static const char *after(const char *l, const char *w) { while (*w && toupper((u8)*l) == *w) l++, w++; return *w ? 0 : l; }
static void at_line(char *l) {
    const char *q; int ok = 1, v; while (*l == ' ' || *l == '\n') l++; if (!*l) return; for (v = 0; l[v]; v++) if ((u8)l[v] < 32 || (u8)l[v] > 126) l[v] = '?'; if (hf.lines++ < 80) klog("bluetooth: call  < %s\n", l);
    if ((q = after(l, "AT+BRSF="))) hf.feat = atoi(q), at_say("+BRSF: 512");                       /* 512: a codec can be agreed on. No calls waiting, no voice dialling, no ringing: there is no telephone behind it */
    else if ((q = after(l, "AT+BAC="))) { hf.codecs = 0; while (*q) { v = atoi(q); if (v > 0 && v < 8) hf.codecs |= 1 << v; while (*q && *q != ',') q++; if (*q) q++; } }
    else if (after(l, "AT+CIND=?")) at_say("+CIND: (\"service\",(0,1)),(\"call\",(0,1)),(\"callsetup\",(0-3)),(\"callheld\",(0-2)),(\"signal\",(0-5)),(\"roam\",(0,1)),(\"battchg\",(0-5))");
    else if (after(l, "AT+CIND?")) at_say("+CIND: 1,%d,0,0,5,0,5", tk.hold); else if ((q = after(l, "AT+CMER="))) { v = 0; while (*q && v < 3) if (*q++ == ',') v++; hf.events = atoi(q) == 1; hf.slc = 1; }
    else if ((q = after(l, "AT+BCS="))) { hf.acked = atoi(q); if (hf.acked < 1) hf.acked = -1; }
    else if (after(l, "AT+BCC")) { ok = tk.want && hs.c && hs.c->b && hs.c->b->mic; if (ok && !tk.hold) tk.next = 0; }      /* it wants the link for voices. Nobody listens: no */
    else if ((q = after(l, "AT+VGS="))) { int far, w; v = atoi(q); bt_volume_far(&far, &w); if (tk.hold && far && v >= 0 && v < 16 && (w * 15 + 50) / 100 != v) audio_far_now(v * 100 / 15); }
    else if ((q = after(l, "AT+XAPL="))) hf.apple = 1, at_say("+XAPL=iPhone,2");                  /* Apple's own: who they are; we take reports about the battery (2) */
    else if ((q = after(l, "AT+IPHONEACCEV="))) { int n = atoi(q), k; while (*q && *q != ',') q++; while (n-- > 0 && *q) { k = atoi(++q); while (*q && *q != ',') q++; if (!*q) break; v = atoi(++q); while (*q && *q != ',') q++; if (k == 1 && v >= 0 && v < 10) hf.power = (v + 1) * 10; } }
    else if ((q = after(l, "AT+BIEV=2,"))) { v = atoi(q); if (v >= 0 && v <= 100) hf.power = v; } else if (after(l, "AT+CHLD=?")) at_say("+CHLD: 0"); else if (after(l, "AT+COPS?")) at_say("+COPS: 0,0,\"sildenOS\"");
    else if (!strcmp(l, "AT") || after(l, "AT+CLIP=") || after(l, "AT+CCWA=") || after(l, "AT+CMEE=") || after(l, "AT+NREC=") || after(l, "AT+VGM=") || after(l, "AT+BIA=") || after(l, "AT+BIEV=") || after(l, "AT+COPS=") || after(l, "AT+CNUM") || after(l, "AT+CLCC") || after(l, "AT+CHUP") || after(l, "AT+CSCS=") || after(l, "AT+BTRH?")) ok = 1;      /* nothing to do, but no reason to refuse */
    else ok = 0; at_say(ok ? "OK" : "ERROR");
}
static void at_in(const u8 *p, int n) { for (; n > 0; n--, p++) { if (*p == '\r') { rf.line[rf.nline] = 0; if (rf.over) at_say("ERROR"); else at_line(rf.line); rf.nline = rf.over = 0; } else if (rf.nline < AT_MOST) { if (*p) rf.line[rf.nline++] = (char)*p; } else rf.over = 1; } }
/* orders about the cable itself (GSM 07.10, 5.4.6) */
static void rf_about(const u8 *p, int n) {
    while (n >= 2) { int type = p[0] >> 2, order = p[0] >> 1 & 1, l = p[1] >> 1; const u8 *d = p + 2; u8 b[8]; if (!(p[1] & 1) || l > n - 2) return;
        if (type == 0x20 && l >= 8) { int m = r16(d + 4), most = 660; if (m > most) m = most; if (m < 16) m = 16; rf.mtu = m > 127 ? 127 : m; rf.credit = d[7] & 7; if (order) { rf.cfc = d[1] >> 4 == 15; memcpy(b, d, 8); b[1] = rf.cfc ? 0xE0 : 0; b[3] = 0; w16(b + 4, m); b[6] = 0; b[7] = rf.cfc ? 7 : 0; rf_mcc(0x20, 0, b, 8); } else rf.cfc = d[1] >> 4 == 14, rf.pn = 1; }
        else if (type == 0x38 && l >= 2) { if (d[0] >> 2 == rf.dlci) rf.stop = !rf.cfc && d[1] & 2; if (order) rf_mcc(0x38, 0, d, l); rf_flush(); }
        else if (!order) { } else if (type == 0x24 && l >= 1) { static const u8 as[7] = { 3, 3, 0, 0x11, 0x13, 0x7F, 0x3F }; if (l >= 8) rf_mcc(0x24, 0, d, 8); else b[0] = d[0], memcpy(b + 1, as, 7), rf_mcc(0x24, 0, b, 8); }
        else if (type == 0x14 || type == 8) rf_mcc(type, 0, d, l); else if (type == 0x28 || type == 0x18) { rf.stop = type == 0x18; rf_mcc(type, 0, d, 0); rf_flush(); } else b[0] = p[0], rf_mcc(4, 0, b, 1); p += 2 + l; n -= 2 + l; }
}
static void rf_in(Con *c, Ch *h, const u8 *p, int n) {
    int dlci, ctl, l, hd = 3, cr = 0; if (rf.c != c || rf.l != h->lcid || n < 4) return; dlci = p[0] >> 2; ctl = p[1] & ~0x10; if (p[2] & 1) l = p[2] >> 1; else { if (n < 5) return; l = p[2] >> 1 | p[3] << 7; hd = 4; } if (ctl == 0xEF && p[1] & 0x10 && dlci && rf.cfc) cr = 1;
    if (hd + cr + l + 1 != n || p[n - 1] != crc8(p, ctl == 0xEF ? 2 : 3)) { if (rf.wrong++ < 3) klog("bluetooth: call: a damaged packet, %d bytes\n", n); return; }
    if (ctl == 0x2F) { if (!dlci) rf.mux = 2, rf_say(0, 0x63); else if (rf.mux == 2 && dlci == (RFOURS << 1 | (rf.init != 0)) && (rf.dl != 2 || rf.dlci == dlci)) { rf.dlci = dlci; rf.dl = 2; rf_say(dlci, 0x63); rf_modem(); } else rf_say(dlci, 0x0F); }
    else if (ctl == 0x63) { if (!dlci) { if (rf.mux == 1) rf.mux = 2; } else if (dlci == rf.dlci && rf.dl == 1) rf.dl = 2, rf_modem(); } else if (ctl == 0x0F) { if (!dlci) rf.mux = -1; if (!dlci || dlci == rf.dlci) rf.dl = -1, hf.slc = 0; }
    else if (ctl == 0x43) { rf_say(dlci, dlci && dlci != rf.dlci ? 0x0F : 0x63); if (!dlci) rf.mux = 0; if (!dlci || dlci == rf.dlci) rf.dl = 0, hf.slc = 0; }
    else if (ctl == 0xEF && !dlci) rf_about(p + hd, l); else if (ctl == 0xEF && dlci == rf.dlci && rf.dl == 2) { if (cr) { rf.credit += p[hd]; if (rf.credit > 500) rf.credit = 500; } if (l) { at_in(p + hd + cr, l); if (rf.dl == 2 && rf.cfc && ++rf.eaten >= 4) rf_out(rf.dlci, rf.init, 0xEF, rf.eaten, 0, 0), rf.eaten = 0; } rf_flush(); }
}

/* ---- its list: which number its serial cable has. The list is a tree of values (volume 3, part B, 3), and may say anything ---- */
static int leaf(const u8 *p, int n, int *hd) { int t, l; if (n < 1) return -1; t = p[0] & 7; *hd = 1; if (t < 5) l = p[0] >> 3 ? 1 << t : 0; else { *hd = 1 + (1 << (t - 5)); if (n < *hd || t == 7) return -1; l = t == 5 ? p[1] : p[1] << 8 | p[2]; } return *hd + l > n ? -1 : l; }      /* how long the value at p is, without its head; -1: that cannot be */
static void hf_read(const u8 *p, int n, int deep, int top) {           /* top: a list of attributes, number and value in turn */
    int hd, l, id = -1, was = 0; while (n > 0 && (l = leaf(p, n, &hd)) >= 0) { const u8 *d = p + hd; int uuid = p[0] == 0x19 ? d[0] << 8 | d[1] : p[0] == 0x1A ? d[2] << 8 | d[3] : p[0] == 0x1C ? d[2] << 8 | d[3] : 0;
        if (top) { if (id < 0) id = p[0] == 9 ? d[0] << 8 | d[1] : 0; else { if (id == 4 && !hf.chan) hf_read(d, l, deep + 1, 0); else if (id == 9) hf_read(d, l, deep + 1, 0); else if (id == 0x311 && p[0] == 9) hf.can = d[0] << 8 | d[1]; id = -1; } }
        else if (p[0] >> 3 == 6 && deep < 5) hf_read(d, l, deep + 1, l > 3 && d[0] == 9); else if (uuid) was = uuid; else if (was == 3 && p[0] == 8 && d[0] > 0 && d[0] < 31) hf.chan = d[0]; else if (was == 0x111E && p[0] == 9) hf.ver = d[0] << 8 | d[1]; p += hd + l; n -= hd + l; }
}
static int hf_find(Con *c) {
    static u8 all[1200]; static const u8 q[] = { 0x35, 3, 0x19, 0x11, 0x1E, 2, 0, 0x35, 9, 9, 0, 4, 9, 0, 9, 9, 3, 0x11 }; Ch *h = ch_ask(c, 1); int n; if (!h) return 0; WAIT(h->st == 3 || !h->st || !c->on, 6000) if (!c->on || h->st != 3) { strcpy(why, "it does not say what it can do"); return 0; }
    n = sdp_ask(c, h, q, sizeof q, all, sizeof all); if (c->on) ch_shut(c, h); hf.chan = 0; if (n > 0) hf_read(all, n, 0, 0); if (hf.chan) { klog("bluetooth: call: the headset has it at %d, version %x, abilities %x\n", hf.chan, hf.ver, hf.can); return 1; } strcpy(why, "it has no microphone that sildenOS knows"); if (n > 0) hf.none = 1; return 0;
}
/* everything up to where a call could begin */
static int hf_join(Con *c) {
    Ch *h; u8 b[8]; if (hf.c != c) { memset(&hf, 0, sizeof hf); hf.c = c; } if (rf.c == c && hf.slc) return 1; if (!c->on || c->enc <= 0) { strcpy(why, "it hung up"); return 0; } if (rf.c == c && rf_ch()) { WAIT(hf.slc || !c->on || !rf_ch(), 5000) if (hf.slc) return 1; rf_shut(); }      /* it has come by itself, and is at it */
    if (!hf.chan && !hf_find(c)) return 0; if (rf.c == c && rf_ch()) { WAIT(hf.slc || !c->on || !rf_ch(), 5000) if (hf.slc) return 1; } if (!(h = ch_ask(c, 3))) { strcpy(why, "too many channels"); return 0; } rf_new(c, h->lcid, 1);
    WAIT(!(h = rf_ch()) || h->st == 3, 6000) if (!(h = rf_ch()) || h->st != 3) { strcpy(why, "it does not open its channel for calls"); goto no; } rf.mux = 1; rf_order(0, 0x2F); WAIT(rf.mux != 1 || !rf_ch(), 5000) if (rf.mux != 2) { strcpy(why, "it does not answer on its channel for calls"); goto no; }
    rf.dlci = hf.chan << 1; b[0] = (u8)rf.dlci; b[1] = 0xF0; b[2] = 7; b[3] = 0; w16(b + 4, h->mtu - 6 < 127 ? h->mtu - 6 : 127); b[6] = 0; b[7] = 7; rf_mcc(0x20, 1, b, 8); WAIT(rf.pn || rf.dl || !rf_ch(), 4000)
    if (rf_ch() && !rf.dl) { rf.dl = 1; rf_order(rf.dlci, 0x2F); } WAIT(rf.dl != 1 || !rf_ch(), 6000) if (rf.dl != 2) { strcpy(why, "it refuses its line for calls"); hf.chan = 0; goto no; } WAIT(hf.slc || rf.dl != 2 || !rf_ch(), 8000) if (hf.slc) return 1; strcpy(why, "it says nothing on its line for calls");
no: if (rf.c == c) rf_shut(); return 0;
}

/* ---- the link for voices ---- */
static void say_in_call(int on) { if (hf.slc && hf.events) at_say("+CIEV: 2,%d", on); }      /* some headsets only switch their microphone on for a call */
static void talk_volume(int v) { int far, w; bt_volume_far(&far, &w); tk.gain = 256; if (!tk.hold || !far) return; if (hf.feat & 16) at_say("+VGS: %d", (v * 15 + 50) / 100); else tk.gain = v * v * 256 / 10000; }      /* those that set their volume themselves get everything at full level: then they must be told, or it is made quieter here */
static void talk_line(char *o, int n) { char u[200]; btusb_voiced(u, sizeof u); snprintf(o, n, "%s, setting %d, %d bytes; in %u packets, %u unsure, %u strange, %u too many, %u frames, %u filled, %u torn; loudest %u; out %u, %u silent, %d ready; %s", v_wide ? "mSBC 16 kHz" : "8 kHz", tk.alt, v_pack, v_in, v_unsure, v_strange, v_full, v_frames, v_holes, v_torn, v_peak, v_out, v_mute, vo_level(), u); }
static void talk_ended(const char *w) { char o[600]; talk_line(o, sizeof o); klog("bluetooth: call: %s after %d s: %s\n", w, (int)((ticks_ms() - tk.since) / 1000), o); }
/* a link for voices, as Linux asks for it (net/bluetooth/hci_conn.c: the ways T2, T1 for mSBC, S3, S2, S1, D1, D0 for plain samples), one way after the other. 0: none */
static int talk_link(Con *c, int wide) {
    static const struct { int type, late, again; } w[7] = { { 0x0380, 13, 2 }, { 0x03C8, 8, 2 }, { 0x0380, 10, 1 }, { 0x0380, 7, 1 }, { 0x03C8, 7, 1 }, { 0x03C4, 0xffff, 1 }, { 0x03C1, 0xffff, 1 } }; int i, s; u8 b[17];
    for (i = wide ? 0 : 2; i < (wide ? 2 : 7) && c->on && tk.want; i++) { w16(b, c->h); w16(b + 2, 8000); w16(b + 4, 0); memcpy(b + 6, b + 2, 4); w16(b + 10, w[i].late); w16(b + 12, wide ? 0x63 : 0x60); b[14] = (u8)w[i].again; w16(b + 15, w[i].type); tk.got = 0; tk.h = 0; s = cmd(0x0428, b, 17); if (!s) { WAIT(tk.got || !c->on, 8000) s = tk.got ? tk.st : 0x100; } if (!s && tk.h) return 1; klog("bluetooth: call: no link for %s, way %d: %x %s\n", wide ? "mSBC" : "plain samples", i, s, text_of(s)); if (s == 0x100) break; }
    return 0;
}
static void talk_unlink(void) { u8 b[3]; if (!tk.h) return; w16(b, tk.h); b[2] = 0x13; post(0x0406, b, 3); WAIT(!tk.h, 3000) if (tk.h) klog("bluetooth: call: the link does not end\n"), tk.h = 0; }
/* the music again */
static void music_on(Con *c) { tk.hold = tk.on = 0; vo_on = 0; hs.asked = 0; hs.starts = hs.refused = hs.slow = hs.renewed = 0; hs.quiet = 0; if (c->on && hs.c == c && (hs.state < H_OPEN || !ch_l(c, c->amed))) { hs.theirs = 0; if (!hs_join(c, 0)) klog("bluetooth: the music does not come back: %s\n", why); } }
static int talk_on(Con *c) {
    u8 s[1]; int wide, a; u64 t = ticks_ms(); why[0] = 0; if (!hf_join(c)) return 0; if (!tk.want) return 1; tk.hold = 1; s[0] = (u8)(hs.seid << 2); if (hs.state == H_PLAYS) { if (!hs_ask(c, 9, s, 1)) klog("bluetooth: call: the music does not pause\n"); if (hs.state == H_PLAYS) hs.state = H_OPEN; } cmd1(0x0C5B, 1); talk_volume(audio_far_want()); say_in_call(1);
    wide = tk.step < 2 && hf.codecs & 4 && hf.feat & 0x80;
    for (;; wide = 0) { if (hf.feat & 0x80) { hf.acked = 0; at_say("+BCS: %d", wide ? 2 : 1); WAIT(hf.acked || !hf.slc || !c->on, 5000) if (hf.acked != (wide ? 2 : 1)) { klog("bluetooth: call: asked for %s, its answer: %d\n", wide ? "mSBC" : "plain samples", hf.acked); if (wide) continue; } } if (!c->on || !hf.slc || !tk.want || talk_link(c, wide) || !wide) break; }
    if (!tk.h) { if (tk.want && !why[0]) strcpy(why, c->on ? "it does not open the link for its voice" : "it hung up"); goto out; }
    if (!(a = btusb_voice(wide, tk.step == 1))) { snprintf(why, sizeof why, "%s", btusb_why); tk.given_up = 1; goto out; } voice_reset(wide, tk.h, !wide ? 48 : a == 6 ? 60 : 24); tk.alt = a; tk.at = -1; tk.since = ticks_ms(); tk.told = 0; tk.hushed = 0; vo_on = 1; tk.on = 1; klog("bluetooth: call: the microphone is on, %s, %d ms\n", wide ? "mSBC at 16 kHz" : "8 kHz", (int)(ticks_ms() - t)); return 1;
out: talk_unlink(); say_in_call(0); music_on(c); return !tk.want;
}
static void talk_off(Con *c) { int was = tk.on; if (was) talk_ended("ends"); vo_on = 0; tk.on = 0; talk_unlink(); btusb_voice_off(); if (c->on) say_in_call(0); music_on(c); }
static void talk_gone(Con *c) { if (hs.c == c) { if (tk.on) talk_ended("breaks off"); vo_on = 0; tk.h = tk.on = tk.hold = tk.step = tk.falls = tk.given_up = 0; btusb_voice_off(); } if (rf.c == c) memset(&rf, 0, sizeof rf); if (hf.c == c) memset(&hf, 0, sizeof hf); }
/* from bt_feed(), while in a call: what came is handed on, what is played goes to the timer some hundredths of a second ahead */
static void talk_feed(void) {
    static i16 pcm[361 * 2]; i16 o[UNIT], z[UNIT]; int r, k, n; if (!tk.on) return; voice_take(); if (!audio_aired()) { tk.hushed = 1; return; }
    for (k = 0; k < 24; k++) { r = audio_take(&tk.at, pcm, 360); if (!r) break; if (r < 0 || tk.hushed) { memset(z, 0, sizeof z); while (vo_level() < 5) vo_put(z); tk.hushed = 0; if (r < 0) continue; } n = vo_level(); tk.at += n > 7 ? 361 : n < 3 ? 359 : 360; if (n > 12) continue; down(pcm, o, v_wide, tk.gain); vo_put(o); }      /* a frame more or less now and then keeps step with the chip's clock */
}
/* somebody listens and there is no voice: the link is on its way, or it was in vain, or the headset has gone. Programs then hear silence at the usual pace, for one that gets nothing at all may give up */
static void talk_blank(void) { static const i16 none[320]; static u64 at; u64 now = ticks_ms(); if (!tk.want || tk.on) { at = 0; return; } if (!at || now - at > 500) at = now; for (; now - at >= 20; at += 20) heard_(none, 320, 16000); }
static void hf_note(void) { if (!hf.noted) klog("bluetooth: call: ready, abilities %x, codecs %x%s\n", hf.feat, hf.codecs, hf.apple ? ", by Apple" : ""); hf.noted = 1; }      /* once for each connection, also when the headset came by itself */
/* from bt_tick(): 1 when something has begun */
static int talk_tick(void) {
    Con *c = hs.c; u64 now = ticks_ms(); int want; if (!c || !c->ready || !c->b || c->enc <= 0) return 0; want = tk.want && c->b->mic; if (hf.c != c) { memset(&hf, 0, sizeof hf); hf.c = c; hf.at = now + 3000; }
    if (hf.slc) hf_note(); if (tk.want) tk.stop_at = 0; else if (!tk.stop_at) tk.stop_at = now + 700; jc = c; if (tk.hold && !want && (tk.want || now > tk.stop_at)) { begin(J_HUSH); return 1; }      /* not at once: a program may only be looking for another sound */
    if (tk.on && !tk.h) { talk_ended("the link is gone"); vo_on = tk.on = 0; btusb_voice_off(); tk.next = now + 1500; if (++tk.falls > 4) tk.given_up = 1; begin(J_HUSH); return 1; } if (tk.on && !btusb_voice_there()) { klog("bluetooth: call: the USB controller is gone\n"); tk.next = now + 3000; if (++tk.falls > 4) tk.given_up = 1; begin(J_HUSH); return 1; }
    if (want && !tk.on && !tk.given_up && now > tk.next) { begin(J_TALK); return 1; } if (tk.on && now - tk.since > 60000) tk.falls = 0;
    if (tk.on && tk.told < 1 && now - tk.since > 3000) { char o[600]; int bad = !v_in || !v_frames; talk_line(o, sizeof o); tk.told = 1; klog("bluetooth: call: %s: %s\n", bad ? !v_in ? "nothing comes in" : "what comes in is no sound" : "after 3 s", o); if (bad) { if (tk.step < 2) tk.step = v_wide && tk.alt == 6 ? 1 : 2; else { tk.given_up = 1; talk_sorry("The headset's microphone gives no sound. The sound stays good"); } tk.next = 0; begin(J_HUSH); return 1; } }      /* the next way. What the chip says is in the log */
    if (tk.on && tk.told && now - tk.since > 30000 * tk.told) { char o[600]; tk.told++; talk_line(o, sizeof o); klog("bluetooth: call: %s\n", o); }
    if (c->b->mic && !tk.hold && !hf.slc && !hf.none && hf.tries < 3 && now > hf.at) { hf.tries++; hf.at = now + 20000; begin(J_HANDS); return 1; } if (!c->b->mic && rf.c) rf_shut(); return 0;
}
static void talk_work(int j) {
    Con *c = jc; if (!c || !c->on || hs.c != c) return; if (j == J_HUSH) { talk_off(c); return; } if (j == J_HANDS) { why[0] = 0; if (hf_join(c)) hf_note(); else klog("bluetooth: call: not ready: %s\n", why); return; }
    if (!talk_on(c)) { klog("bluetooth: call: that did not work: %s\n", why); tk.next = ticks_ms() + 4000; if (++tk.falls > 2 || hf.none || tk.given_up) { tk.given_up = 1; talk_sorry(why[0] ? why : "that did not work"); } }
}
/* ---- for the others. bt_mic: a program begins to listen (1), or has stopped (0), and this microphone was chosen; 0: there is none, or it is switched off. It returns at once ---- */
static int hf_vain(void) { return !hf.slc && hf.tries > 2 && ticks_ms() > hf.at; }                    /* asked three times, and its line for calls never got ready */
int bt_mic_there(char *name, int n) { Con *c = hs.c; if (!c || !c->ready || !c->b || !c->b->mic || (hf.c == c && (hf.none || hf_vain()))) return 0; if (name && n > 0) snprintf(name, n, "%s", c->b->name); return 1; }
int bt_mic(int on) { if (!on) { if (tk.want) klog("bluetooth: call: nobody listens any more\n"); tk.want = 0; return 1; } if (!bt_mic_there(0, 0)) return 0; if (!tk.want) klog("bluetooth: call: a program listens\n"), tk.given_up = tk.falls = 0, tk.next = 0; tk.want = 1; return 1; }
/* the switch in "devices". id: as bt_device() gives it, without "bt:". 0: no such headset */
int bt_mic_switch(const char *id, int on) { int j; char s[20]; for (j = 0; j < BONDS; j++) if (bond[j].have && bond[j].snd) { hexs(bond[j].addr, 6, s); if (strcmp(s, id)) continue; bond[j].mic = on; save(); klog("bluetooth: the microphone of %s is switched %s\n", bond[j].name, on ? "on" : "off"); if (hf.c) hf.tries = 0, hf.at = 0, hf.none = 0; return 1; } return 0; }
int bt_mic_state(const char *id) { int j; char s[20]; for (j = 0; j < BONDS; j++) if (bond[j].have && bond[j].snd) { hexs(bond[j].addr, 6, s); if (!strcmp(s, id)) return !bond[j].mic ? 0 : hs.c && hs.c->b == &bond[j] ? hf.none ? 4 : hf_vain() ? 5 : tk.on ? 3 : 2 : 1; } return 0; }      /* 0 off, 1 on, 2 and connected, 3 listens, 4 it has none, 5 it does not get ready */
static void hands_line(void) { char o[600]; btusb_ways(o, sizeof o); printf(T_SUB "voices    " T_TEXT "%s; the chip takes %d x %d\n", o, sco_len, sco_n); if (!hs.c || !hs.c->b || !hs.c->b->mic) return; printf(T_SUB "calls     " T_TEXT "%s, line %d, version %x, abilities %x %x, codecs %x", hf.none ? "no microphone" : hf.slc ? "ready" : "not ready", hf.chan, hf.ver, hf.can, hf.feat, hf.codecs); if (hf.power) printf(", battery %d%%", hf.power); if (tk.on) talk_line(o, sizeof o), printf("\n          %s", o); printf("\n"); }
