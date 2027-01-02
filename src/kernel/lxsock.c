/* Sockets for the programs of lx.c.
 *   Unix sockets lead from one program to another, with files as luggage (SCM_RIGHTS), or to the windows: who connects to /run/user/1000/wayland-0 talks with wl.c.
 *   Internet sockets lead to net.c, which belongs to the main core: between it and the helpers are rings, and lxnet_pump() there moves what is in them. The firewall is asked like for
 *   any other program. TCP to the outside, and questions to the name server; UDP to everybody else only for Discord, whose calls need it, and for Steam and its games, which reach the other players that way, through Valve's relays or directly (fw_talk in firewall.c). Nobody can connect to a program from outside. What one program offers at 127.0.0.1 another of ours can reach
 *   (Discord waits there for the browser): that never becomes a packet, and is a Unix socket with another kind of address.
 * unix(7), tcp(7), socket(2) and their neighbours of the Linux manual say how all this behaves. */
#include "lx.h"
#include "wl.h"
#include "net.h"
#undef ENOENT
#undef ERANGE
typedef struct Msg { struct Msg *next; int n, at, nf, pid; File *f[1]; } Msg;     /* the files, then the bytes */
typedef struct { Msg *first, *last; int n, readers, writers, msgs, ends; u32 moved, at; } Chan; enum { CAP = 208 << 10, MAXF = 253 };
enum { S_NEW, S_BOUND, S_LISTEN, S_ON, S_GOES, S_FAILED };
/* the rings of an internet socket. w: written so far, r: read; each is changed by one side only */
enum { NRX = 1 << 18, NTX = 1 << 17, NNET = 256 }; enum { W_NOTHING, W_OPEN, W_CLOSE }; enum { N_NEW, N_GOES, N_ON, N_ERR, N_GONE };
typedef struct Net_ { volatile int want, st, err, eof, shut; u32 ip; int port, lport, udp, call; u8 *rx, *tx; volatile u64 first; volatile u32 rw, rr, tw, tr; Tcp *t; u64 at; } Net_;
typedef struct Sock { int dom, type, st, err, passcred, nowait_err; Chan *in, *out; u64 no; char name[108], peer[108]; struct Sock *next; File *wait[64]; int nwait; Net_ *net; u32 ip, lip; int port, lport, loc, pid, peerpid; u64 rto; int shut_r; u32 fip; int fport; } Sock;      /* loc: inside this PC. lip, lport: its own address. fip, fport: where the last datagram came from. pid: whose it is */
#define SK(f) ((Sock *)(f)->x)
static Sock *named; static Net_ *volatile nets[NNET]; static int nport;
/* ---- the messages on their way ---- */
static u8 *bytes(Msg *m) { return (u8 *)&m->f[m->nf ? m->nf : 1]; } static Msg *msg_new(int n, int nf) { Msg *m = malloc(sizeof *m + (nf > 1 ? nf - 1 : 0) * 8 + n); if (m) m->next = 0, m->n = n, m->at = 0, m->nf = nf, m->pid = cur ? cur->pid : 0; return m; }
static void put_msg(Chan *c, Msg *m) { if (c->last) c->last->next = m; else c->first = m; c->last = m; c->n += m->n; c->msgs++; c->moved++; lx_poke(&c->at); }
static void drop_msg(Chan *c) { Msg *m = c->first; int i; c->n -= m->n - m->at; c->msgs--; c->first = m->next; if (!c->first) c->last = 0; for (i = 0; i < m->nf; i++) if (m->f[i]) lx_close(m->f[i]); free(m); }
static Chan *chan_new(void) { Chan *c = calloc(1, sizeof *c); if (c) c->readers = c->writers = 1, c->ends = 2; return c; }
/* one end is closed. ends: how many still have it, which is not the same as writers: shutdown() ends the writing, and the socket is still there. Dropping what was never read can close the other end, when that was in it */
static void chan_put(Chan *c, int reader) { if (!c) return; if (reader) { c->readers = 0; while (c->first) drop_msg(c); } else c->writers = 0; c->moved++; lx_poke(&c->at); if (!--c->ends) { while (c->first) drop_msg(c); free(c); } }
static int full(Chan *c, int n) { return c->n && (c->n + n > CAP || c->msgs > 4096); }
static File *sk_file(int dom, int type, int fl) { File *f = file_new(F_SOCK); Sock *s; if (!f) return 0; if (!(s = calloc(1, sizeof *s))) { free(f); return 0; } s->dom = dom; s->type = type; s->pid = cur->pid; f->x = s; f->flags = 2 | (fl & 0x800); return f; }

/* one line of /proc/net/tcp or udp: with the number there and what is open in /proc/N/fd, lsof finds out whose a connection is. Steam's client asks that way who has come to its port at 127.0.0.1 */
int sk_line(File *f, int udp, char *b, int cap, int k) { Sock *s = SK(f); int on; if (s->dom != 2 || (s->type == 2) != udp) return 0; on = s->st == S_ON || (s->net && s->net->st == N_ON); if (s->st == S_NEW && !s->net) return 0;
    return snprintf(b, cap, "%4d: %08X:%04X %08X:%04X %02X 00000000:00000000 00:00000000 00000000  1000        0 %u 1 0000000000000000 100 0 0 10 0\n", k, s->loc || s->lip ? s->loc && s->in ? 0x0100007F : s->lip : s->ip ? net_mine(s->ip) : 0, s->net && s->net->lport ? s->net->lport : s->lport, s->st == S_LISTEN ? 0 : s->ip, s->st == S_LISTEN ? 0 : s->port, s->st == S_LISTEN ? 10 : on ? 1 : 7, f->no); }

/* ---- the internet, seen from the helpers ---- */
static int net_slot(Net_ *n) { int i; for (i = 0; i < NNET; i++) if (!nets[i]) { nets[i] = n; return 1; } return 0; }
static Net_ *net_new(u32 ip, int port, int udp) { Net_ *n = calloc(1, sizeof *n); if (!n) return 0; n->rx = malloc(NRX); n->tx = malloc(NTX); n->ip = ip; n->port = port; n->udp = udp; n->call = !udp && job[cur->job].desk == 1; n->lport = 61000 + nport++ % 4000; n->want = W_OPEN; if (!n->rx || !n->tx || !net_slot(n)) { free(n->rx); free(n->tx); free(n); return 0; } lx_work++; return n; }
static void net_drop(Sock *s) { if (s->net) s->net->want = W_CLOSE, s->net = 0, lx_work++; }      /* the main core gives it back */
static u32 ring_in(u8 *ring, u32 size, volatile u32 *w, u32 r, const u8 *d, u32 n) { u32 done = 0, at = *w; if (n > size - (at - r)) n = size - (at - r); while (done < n) { u32 p = at % size, k = size - p; if (k > n - done) k = n - done; memcpy(ring + p, d + done, k); at += k; done += k; } *w = at; return n; }
static u32 ring_out(const u8 *ring, u32 size, u32 w, volatile u32 *r, u8 *d, u32 n) { u32 done = 0, at = *r; if (n > w - at) n = w - at; while (done < n) { u32 p = at % size, k = size - p; if (k > n - done) k = n - done; memcpy(d + done, ring + p, k); at += k; done += k; } *r = at; return n; }

/* ---- where a call's bytes are ---- */
typedef struct { Iov v[1024]; int n; u64 all; } Vec; static Vec vv;          /* under the lock, one call at a time */
static int vec_get(u64 a, u64 n) { u64 i; vv.n = (int)n; vv.all = 0; if (n > 1024) return -EMSGSIZE; if (n && !uget(cur->m, vv.v, a, n * 16)) return -EFAULT; for (i = 0; i < n; i++) { if (vv.v[i].n > 1u << 30) return -EINVAL; vv.all += vv.v[i].n; } return 0; }
static int vec_move(u64 at, u8 *own, u64 n, int out) { int i; for (i = 0; i < vv.n && n; i++) { u64 k = vv.v[i].n; if (at >= k) { at -= k; continue; } k -= at; if (k > n) k = n; if (!ucopy(cur->m, own, vv.v[i].a + at, k, out)) return 0; own += k; n -= k; at = 0; } return 1; }

/* ---- the state ---- */
static int un(File *f) { return SK(f)->dom != 2 || SK(f)->loc; } static int from_pid;
int sk_has(File *f) { Sock *s = SK(f); if (un(f)) return s->in ? s->type == 1 ? s->in->n : s->in->first ? s->in->first->n : 0 : 0; return s->net ? (int)(s->net->rw - s->net->rr) : 0; }
u32 sk_stamp(File *f) { Sock *s = SK(f); if (s->st == S_LISTEN) return s->nwait; if (s->dom == 16) return s->in->moved; if (un(f)) return s->in ? s->in->moved + s->out->moved : 0; return s->net ? s->net->rw + s->net->tr + s->net->st : 0; }
/* where that stands: one or two places, 0: with the network of the main core */
void sk_places(File *f, u32 **a, u32 **b) { Sock *s = SK(f); *a = *b = 0; if (s->dom == 16) *a = &s->in->at; else if (un(f)) { if (s->st == S_LISTEN || !s->in) *a = &f->at; else *a = &s->in->at, *b = &s->out->at; } }
extern u32 lx_net_at(void); u32 sk_at(File *f) { Sock *s = SK(f); if (s->dom == 16) return s->in->at; if (un(f)) return s->st == S_LISTEN || !s->in ? f->at : (i32)(s->in->at - s->out->at) > 0 ? s->in->at : s->out->at; return lx_net_at(); }
int sk_ready(File *f) {
    Sock *s = SK(f); int r = 0; if (s->st == S_LISTEN) return s->nwait ? 1 : 0; if (s->dom == 16) return s->in->first ? 5 : 4; if (un(f)) { if (!s->in) return s->type == 2 ? 4 : 4 | 16; if (s->in->first || !s->in->writers || s->shut_r) r |= 1; if (!full(s->out, 4096)) r |= 4; if (!s->in->writers) r |= 16; if (!s->out->readers) r |= 4 | (s->in->writers ? 8 : 0); return r; }
    { Net_ *n = s->net; if (!n) return s->type == 2 ? 4 : 4 | 16; if (n->st == N_ERR) return 1 | 4 | 8 | 16; if (n->udp) return 4 | (n->rw != n->rr ? 1 : 0); if (n->st < N_ON) return 0; if (n->rw != n->rr || n->eof || s->shut_r) r |= 1; if (n->tw - n->tr < NTX - 2048 || n->st == N_GONE) r |= 4; if (n->st == N_GONE || (n->eof && n->shut)) r |= 16; return r; }
}
void sk_close(File *f) { Sock *s = SK(f), **p; int i; if (!s) return; for (p = &named; *p; p = &(*p)->next) if (*p == s) { *p = s->next; break; } for (i = 0; i < s->nwait; i++) lx_close(s->wait[i]); chan_put(s->in, 1); chan_put(s->out, 0); net_drop(s); }

/* ---- sending, receiving ---- */
enum { M_PEEK = 2, M_CTRUNC = 8, M_TRUNC = 0x20, M_DONTWAIT = 0x40, M_ALL = 0x100, M_NOSIGNAL = 0x4000, M_CLOEXEC = 0x40000000 };
static i64 later(File *f, int fl) { return f->flags & 0x800 || fl & M_DONTWAIT ? -EAGAIN : BLOCK; }
static i64 broken_(int fl) { if (!(fl & M_NOSIGNAL)) sig_to(cur, 13); return -EPIPE; }
/* in the rings before every datagram: its length, and the port and address of the other side */
typedef struct { u16 n, port; u32 ip; } Dgram;
static i64 udp_put(Sock *s, u32 ip, int port) { u8 b[1500]; Net_ *n; Dgram h; if (!s->net) { if (!(s->net = net_new(ip, port, 1))) return -ENOMEM; if (s->lport) s->net->lport = s->lport; } n = s->net; if (vv.all > 1472) return -EMSGSIZE; if (n->tw - n->tr > NTX - 1600) return -EAGAIN; h.n = (u16)vv.all; h.port = (u16)port; h.ip = ip; if (n->tw == n->tr) n->first = now_ns(); memcpy(b, &h, 8); if (!vec_move(0, b + 8, vv.all, 0)) return -EFAULT; ring_in(n->tx, NTX, &n->tw, n->tr, b, h.n + 8); lx_work++; return (i64)vv.all; }
/* ---- netlink: which addresses this PC has (getifaddrs of glibc, and Chromium, which also wants to be told when that changes) ----
 * Only for looking, and not for Firefox, which has always lived without it and would look into much more */
static u8 nl_[1024]; static int nl_n; static void nl_attr(int type, const void *d, int n) { *(u16 *)(nl_ + nl_n) = (u16)(4 + n); *(u16 *)(nl_ + nl_n + 2) = (u16)type; memcpy(nl_ + nl_n + 4, d, n); nl_n += (4 + n + 3) & ~3; }
static void nl_begin(int type, int fl, u32 seq, int id, const void *head, int n) { memset(nl_, 0, sizeof nl_); *(u16 *)(nl_ + 4) = (u16)type; *(u16 *)(nl_ + 6) = (u16)fl; *(u32 *)(nl_ + 8) = seq; *(u32 *)(nl_ + 12) = (u32)id; memcpy(nl_ + 16, head, n); nl_n = 16 + ((n + 3) & ~3); }
static void nl_end(Sock *s) { Msg *m; *(u32 *)nl_ = (u32)nl_n; if (s->in->msgs < 200 && (m = msg_new(nl_n, 0))) memcpy(bytes(m), nl_, nl_n), put_msg(s->in, m); }
static int nl_bits(u32 m) { int n = 0; for (; m; m &= m - 1) n++; return n; } static int nl_up(void) { return net.state == 2; }
static void nl_link(Sock *s, int i, u32 seq, int fl) { struct { u8 fam, pad; u16 type; int no; u32 flags, change; } h = { 0, 0, (u16)(i == 1 ? 772 : 1), i, i == 1 ? 0x10049 : nl_up() ? 0x11043 : 0x1003, 0 }; u32 mtu = i == 1 ? 65536 : 1500; u8 mac[6], state = i == 1 ? 0 : nl_up() ? 6 : 2; memset(mac, 0, 6); if (i == 2) memcpy(mac, net.mac, 6); nl_begin(16, fl, seq, s->lport, &h, 16); nl_attr(3, i == 1 ? "lo" : "eth0", i == 1 ? 3 : 5); nl_attr(4, &mtu, 4); nl_attr(16, &state, 1); nl_attr(1, mac, 6); nl_end(s); }
static void nl_addr(Sock *s, int i, u32 ip, int gone, u32 seq, int fl) { struct { u8 fam, bits, flags, scope; int no; } h = { 2, (u8)(i == 1 ? 8 : nl_bits(net.mask)), 0x80, (u8)(i == 1 ? 254 : 0), i }; nl_begin(gone ? 21 : 20, fl, seq, s->lport, &h, 8); nl_attr(1, &ip, 4); nl_attr(2, &ip, 4); if (i == 2) { u32 all = ip | ~net.mask; nl_attr(4, &all, 4); } nl_attr(3, i == 1 ? "lo" : "eth0", i == 1 ? 3 : 5); nl_end(s); }
static i64 nl_ask(Sock *s) {
    static u8 b[4096]; u32 at = 0; int zero = 0; if (vv.all > sizeof b) return -EMSGSIZE; if (!vec_move(0, b, vv.all, 0)) return -EFAULT;
    while (at + 16 <= vv.all) { u32 len = *(u32 *)(b + at), seq = *(u32 *)(b + at + 8); int type = *(u16 *)(b + at + 4), fl = *(u16 *)(b + at + 6), fam = len > 16 ? b[at + 16] : 0; if (len < 16 || len > vv.all - at) break;
        if (type == 18 && (fl & 0x300) == 0x300) nl_link(s, 1, seq, 2), nl_link(s, 2, seq, 2); else if (type == 22 && (fl & 0x300) == 0x300) { if (fam == 0 || fam == 2) { nl_addr(s, 1, 0x0100007F, 0, seq, 2); if (nl_up()) nl_addr(s, 2, net.ip, 0, seq, 2); } }
        else { struct { int err; u8 was[16]; } e; e.err = -EOPNOTSUPP; memcpy(e.was, b + at, 16); nl_begin(2, 0, seq, s->lport, &e, 20); nl_end(s); at += (len + 3) & ~3u; continue; } nl_begin(3, 2, seq, s->lport, &zero, 4); nl_end(s); at += (len + 3) & ~3u; } return (i64)vv.all;
}
static void nl_news(void) { static u32 ip; static int up = -1; Sock *s; u32 now = nl_up() ? net.ip : 0; if (up < 0) up = nl_up(), ip = now; if (up == nl_up() && ip == now) return; for (s = named; s; s = s->next) if (s->dom == 16) { if (ip && ip != now && s->port & 0x10) nl_addr(s, 2, ip, 1, 0, 0); if (s->port & 1) nl_link(s, 2, 0, 0); if (now && ip != now && s->port & 0x10) nl_addr(s, 2, now, 0, 0, 0); } up = nl_up(); ip = now; }
/* what is in vv, with files */
static i64 send_(File *f, int fl, File **with, int nf, u32 ip, int port) {
    Sock *s = SK(f); i64 r; u64 n = vv.all; Msg *m;
    if (!un(f)) { Net_ *t = s->net; if (s->type == 2) { if (!ip) ip = s->ip, port = s->port; if (!ip) return -EDESTADDRREQ; return port == 53 || ((job[cur->job].desk == 1 || job[cur->job].desk == 2) && port >= 1024 && (ip ^ net.ip) & net.mask) ? udp_put(s, ip, port) : -ENETUNREACH; }
        if (!t) return broken_(fl); if (t->st == N_ERR) { r = t->err ? -t->err : -EPIPE; t->err = 0; return r == -EPIPE ? broken_(fl) : r; } if (t->st == N_GONE || t->shut) return broken_(fl); if (t->st < N_ON) return later(f, fl); if (!n) return 0;
        { u64 room = NTX - (t->tw - t->tr), done = 0; static u8 b[16384]; if (!room) return later(f, fl); if (n > room) n = room; while (done < n) { u64 k = n - done > sizeof b ? sizeof b : n - done; if (!vec_move(done, b, k, 0)) return done ? (i64)done : -EFAULT; ring_in(t->tx, NTX, &t->tw, t->tr, b, (u32)k); done += k; } lx_work++; return (i64)done; } }
    if (s->dom == 16) return nl_ask(s); if (!s->out) return -ENOTCONN; if (!s->out->readers) return broken_(fl); if (s->type == 1) { if (!n) return 0; if (full(s->out, n > 4096 ? 4096 : (int)n)) return later(f, fl); if (n > CAP) n = CAP; } else { if (n > CAP) return -EMSGSIZE; if (full(s->out, (int)n)) return later(f, fl); }
    if (!(m = msg_new((int)n, nf))) return -ENOMEM; if (!vec_move(0, bytes(m), n, 0)) { m->nf = 0; free(m); return -EFAULT; } if (nf) memcpy(m->f, with, nf * 8); put_msg(s->out, m); return (i64)n;
}
/* into vv. *with: the files that came along, of which the caller gets the message (and has to free it) */
static i64 recv_(File *f, int fl, File **with, int *nf, int *got) {
    Sock *s = SK(f); u64 n = vv.all, done = 0; Chan *c = s->in; *nf = 0; *got = 0;
    if (!un(f)) { Net_ *t = s->net; if (!t) return s->type == 2 ? later(f, fl) : -ENOTCONN; if (t->udp) { u8 b[1502]; Dgram h; do { u32 r = t->rr; if (t->rw == r) return later(f, fl); ring_out(t->rx, NRX, t->rw, &r, (u8 *)&h, 8); ring_out(t->rx, NRX, t->rw, &r, b, h.n); if (!(fl & M_PEEK)) t->rr = r; else if (h.ip && s->ip && (h.ip != s->ip || h.port != s->port)) t->rr = r; } while (h.ip && s->ip && (h.ip != s->ip || h.port != s->port)); /* who has said with whom it talks hears nobody else */ s->fip = h.ip ? h.ip : t->ip; s->fport = h.port; if (h.n > n) *got |= M_TRUNC; else n = h.n; return vec_move(0, b, n, 1) ? fl & M_TRUNC ? h.n : (i64)n : -EFAULT; }
        if (t->rw == t->rr) { if (t->st == N_ERR || t->err) { int e = t->err; t->err = 0; return e ? -e : 0; } if (t->eof || t->st == N_GONE || s->shut_r) return 0; return later(f, fl); }
        { static u8 b[16384]; volatile u32 r = t->rr; if (n > t->rw - r) n = t->rw - r; while (done < n) { u32 k = n - done > sizeof b ? sizeof b : (u32)(n - done); ring_out(t->rx, NRX, t->rw, &r, b, k); if (!vec_move(done, b, k, 1)) return done ? (i64)done : -EFAULT; done += k; if (!(fl & M_PEEK)) t->rr = r; } lx_work++; return (i64)done; } }
    if (!c) return -ENOTCONN; if (!c->first) { if (!c->writers || s->shut_r) return 0; return later(f, fl); }
    from_pid = c->first->pid; if (s->type != 1) { Msg *m = c->first; if (n > (u64)m->n) n = m->n; else if (n < (u64)m->n) *got |= M_TRUNC; if (!vec_move(0, bytes(m), n, 1)) return -EFAULT; if (!(fl & M_PEEK)) { if (m->nf) memcpy(with, m->f, m->nf * 8), *nf = m->nf, memset(m->f, 0, m->nf * 8); n = fl & M_TRUNC ? m->n : n; drop_msg(c); c->moved++; lx_poke(&c->at); } return (i64)n; }
    { Msg *m = c->first; while (m && done < n) { u64 k = m->n - m->at; int had = m->nf, end; if (had && !m->at && done) break; if (k > n - done) k = n - done; if (!vec_move(done, bytes(m) + m->at, k, 1)) return done ? (i64)done : -EFAULT; done += k; if (fl & M_PEEK) { m = m->next; continue; } if (had && m->f[0]) memcpy(with, m->f, had * 8), *nf = had, memset(m->f, 0, had * 8); m->at += (int)k; c->n -= (int)k; end = m->at == m->n; if (end) drop_msg(c), m = c->first; if (had) break; } if (!(fl & M_PEEK)) c->moved++, lx_poke(&c->at); return (i64)done; }
}
static void close_them(File **f, int n) { int i; for (i = 0; i < n; i++) if (f[i]) lx_close(f[i]); }
i64 sk_io(File *f, u64 a, u64 n, int write) { File *w[MAXF]; int nf, got; i64 r; if (n > 1u << 30) n = 1u << 30; vv.v[0].a = a; vv.v[0].n = vv.all = n; vv.n = 1; if (write) return send_(f, 0, 0, 0, 0, 0); r = recv_(f, 0, w, &nf, &got); close_them(w, nf); return r; }

/* ---- addresses ---- */
static u16 sw(u16 x) { return (u16)(x << 8 | x >> 8); }
/* 0 or an error. A path in *path, or an address */
static int addr_get(u64 a, u64 n, int dom, char *path, u32 *ip, int *port) { u8 b[128]; int fam; memset(b, 0, sizeof b); if (n < 2 || n > 126) return -EINVAL; if (!uget(cur->m, b, a, n)) return -EFAULT; fam = b[0] | b[1] << 8; if (dom == 1) { if (fam != 1) return -EINVAL; if (n > 2 && !b[2]) { path[0] = '@'; snprintf(path + 1, 106, "%s", b + 3); } else snprintf(path, 108, "%s", b + 2); return 0; } if (dom == 16) { if (fam != 16 || n < 12) return -EINVAL; memcpy(port, b + 4, 4); memcpy(ip, b + 8, 4); return 0; } if (fam == 0) { *ip = 0; *port = 0; return 0; } if (fam != 2 || n < 16) return -EAFNOSUPPORT; *port = b[2] << 8 | b[3]; memcpy(ip, b + 4, 4); return 0; }
static int addr_put(u64 a, u64 an, int dom, const char *path, u32 ip, int port) { u8 b[128]; int n, room; if (!a || !an) return 0; if (!GET(room, an)) return -EFAULT; memset(b, 0, sizeof b); if (dom == 1) { b[0] = 1; n = path && *path ? 3 + (int)strlen(path) : 2; if (n > 2) strcpy((char *)b + 2, path); if (n > 2 && path[0] == '@') b[2] = 0, n--; } else if (dom == 16) { b[0] = 16; memcpy(b + 4, &port, 4); memcpy(b + 8, &ip, 4); n = 12; } else { b[0] = 2; *(u16 *)(b + 2) = sw((u16)port); memcpy(b + 4, &ip, 4); n = 16; } if (room > n) room = n; if (room < 0) return -EINVAL; return uput(cur->m, a, b, room) && PUT(an, n) ? 0 : -EFAULT; }
static int whole(const char *p, char *o) { if (p[0] == '@') { snprintf(o, 300, "%s", p); return 1; } if (p[0] == '/') snprintf(o, 300, "%s", p); else snprintf(o, 300, "%s/%s", cur->f->cwd, p); return 0; }

/* ---- the windows ---- */
static struct { Wl *c; Chan *in, *out; } wls[32]; static u64 wl_no; static int wl_up[WL_DESKS];
volatile u64 lx_joined;
static int wl_join(Sock *s) { int i, d = cur->job >= TJ ? 3 : job[cur->job].desk;      /* 3: programs from terminals have a place together (linux.c: WINDOW) */ if (!lx_joined && !d) lx_joined = ticks_ms(); for (i = 0; i < 32 && wls[i].c; i++); if (i == 32 || !wl_up[d] || !(wls[i].c = wl_new(d))) return 0; wls[i].in = s->out = chan_new(); wls[i].out = s->in = chan_new(); return 1; }
static void wl_pump(void) {
    int i, k, n, nf; static u8 b[65536]; for (i = 0; i < 32; i++) { void *o[28]; Chan *in = wls[i].in, *out = wls[i].out; if (!wls[i].c) continue;
        while (in->first) { Msg *m = in->first; File *w[MAXF]; k = m->nf; memcpy(w, m->f, k * 8); memset(m->f, 0, k * 8); wl_in(wls[i].c, bytes(m) + m->at, m->n - m->at, (void **)w, k); drop_msg(in); in->moved++; lx_poke(&in->at); }
        while (wl_waits(wls[i].c) && !full(out, 4096)) { Msg *m; nf = 28; n = wl_out(wls[i].c, b, sizeof b, o, &nf); if (!(m = msg_new(n, nf))) break; memcpy(m->f, o, nf * 8); memcpy(bytes(m), b, n); put_msg(out, m); }
        if (!in->writers || wl_dead(wls[i].c)) { wl_gone(wls[i].c); wls[i].c = 0; chan_put(in, 1); chan_put(out, 0); } }
}
int wlx_read(void *o, u64 at, void *to, u32 n) { File *f = o; return f->kind == F_NODE && node_read(f->node, at, to, n) == (i64)n; } void wlx_put(void *o) { lx_close(o); }
void *wlx_text(const char *s, int n) { File *f = file_new(F_NODE); if (!f) return 0; f->node = mem_node(); f->path = strdup("/memfd:text (deleted)"); node_write(f->node, 0, s, n); return f; }
int wlx_give(void *o, const void *d, int n) {      /* into a pipe or a socket */
    File *f = o; const u8 *b = d; int k = 0; if (f->kind == F_NODE) { n = (int)node_write(f->node, f->pos, d, n); if (n > 0) f->pos += n; return n > 0 ? n : -1; } if (f->kind != F_PIPE || f->sub & 1) return -1; if (!f->p->readers) return -1; while (k < n && f->p->n < f->p->cap) f->p->b[(f->p->r + f->p->n++) % f->p->cap] = b[k++]; if (k) f->p->moved++, lx_poke(&f->p->at); return k; }
void *wlx_pipe(void **their) { File *a = file_new(F_PIPE), *b = file_new(F_PIPE); Pipe *p = calloc(1, sizeof *p); if (!a || !b || !p || !(p->b = malloc(65536))) return 0; p->cap = 65536; p->readers = p->writers = 1; a->p = b->p = p; a->sub = 1; b->flags = 1; *their = b; return a; }
int wlx_take(void *o, void *d, int n) { File *f = o; u8 *b = d; int k = 0; while (k < n && f->p->n) b[k++] = f->p->b[f->p->r], f->p->r = (f->p->r + 1) % f->p->cap, f->p->n--; if (k) { f->p->moved++; lx_poke(&f->p->at); return k; } return f->p->writers ? -2 : -1; }
/* a picture has megabytes: which pages it is in is looked up with the lock, and copied without it, so that the other threads go on. The pages stay readable even if the program takes them away */
void wlx_free(int on) { static Th *was; if (on) was = cur, lx_unlock(); else lx_lock(), cur = was; }
int wlx_copy(void *o, u64 at, u32 stride, void *to, u32 to_stride, u32 n, int rows) {
    static u64 *pp; static u64 cap; File *f = o; u64 a = at >> 12, e, i, z; int y, big = (u64)n * rows > 65536; if (rows < 1 || !n) return 1; z = at + (u64)stride * (rows - 1) + n; if (f->kind != F_NODE || z > f->node->size) return 0; e = (z + 4095) >> 12;
    if (e - a > cap) { u64 *q = realloc(pp, (e - a) * 8); if (!q) return 0; pp = q; cap = e - a; } for (i = a; i < e; i++) if (!(pp[i - a] = node_page(f->node, i, 0))) return 0;
    if (big) wlx_free(1); for (y = 0; y < rows; y++) { u64 s = at + (u64)y * stride; u32 done = 0; u8 *d = (u8 *)to + (u64)y * to_stride; while (done < n) { u32 k = 4096 - ((s + done) & 4095); if (k > n - done) k = n - done; memcpy(d + done, (u8 *)pp[((s + done) >> 12) - a] + ((s + done) & 4095), k); done += k; } } if (big) wlx_free(0); return 1;
}
u32 wlx_ms(void) { return (u32)(now_ns() / 1000000) + 1000; }      /* the clock that programs see as CLOCK_MONOTONIC (lx.c) */
void wlx_log(const char *f, ...) { char t[200]; va_list a; va_start(a, f); vsnprintf(t, sizeof t, f, a); va_end(a); klog("%s", t); }

/* ---- the calls ---- */
/* a port of its own for a socket that asked for none */
static int port_used(int port, int type) { Sock *l; for (l = named; l && !(l->dom == 2 && l->type == type && l->lport == port); l = l->next); return l != 0; }
static int free_port(int type) { static int at; int p; do p = 40000 + at++ % 20000; while (port_used(p, type)); return p; }
static i64 connect_(File *f, u64 a, u64 n) {
    char p[108], w[300]; u32 ip = 0; int port = 0, r; Sock *s = SK(f), *l; u64 no = 0; Loc at; if (!un(f) && s->net && s->type == 1) goto on; if ((r = addr_get(a, n, s->dom, p, &ip, &port))) return r;
    if (s->dom == 2 && s->type == 1 && ((ip & 255) == 127 || !ip)) { if (s->in) return -EISCONN; for (l = named; l && !(l->dom == 2 && l->st == S_LISTEN && l->lport == port && (!l->lip || !ip || l->lip == ip)); l = l->next); if (!l) return -ECONNREFUSED; s->loc = 1; s->ip = 0x0100007F; s->port = port; if (!s->lport) s->lport = free_port(1); goto meet; }
    if (un(f)) { if (s->in) return -EISCONN; if (!whole(p, w)) { if ((r = lx_find(&at, w, 1))) return r; no = at.no; if (at.type != 7) return -ECONNREFUSED; } if (no && no == wl_no) { if (!wl_join(s)) return -ECONNREFUSED; s->st = S_ON; snprintf(s->peer, 108, "%s", p); lx_poke(0); return 0; }
        for (l = named; l && !(l->dom == 1 && (no ? l->no == no : !strcmp(l->name, p))); l = l->next); if (!l || l->st != S_LISTEN || l->type != s->type) return -ECONNREFUSED; { Th *o = th_of(l->pid); if (lx_apart(o) && o->job != J_SOUND) return -ECONNREFUSED; }      /* lx.c: not Firefox' messages, but the sound is for all */
meet:   if (l->nwait == 64) return later(f, 0); { File *g = sk_file(s->dom, s->type, 0); if (!g) return -ENOMEM; SK(g)->in = s->out = chan_new(); SK(g)->out = s->in = chan_new(); SK(g)->st = s->st = S_ON; snprintf(SK(g)->name, 108, "%s", l->name); snprintf(s->peer, 108, "%s", l->name); SK(g)->loc = s->loc; SK(g)->ip = SK(g)->lip = 0x0100007F; SK(g)->port = s->lport; SK(g)->lport = l->lport; SK(g)->pid = s->peerpid = l->pid; SK(g)->peerpid = cur->pid; l->wait[l->nwait++] = g; lx_poke(0); return 0; } }
    s->ip = ip; s->port = port; if (s->type == 2) { if (s->net) net_drop(s); return ip && !net_can(ip) ? -ENETUNREACH : 0; } if (!net_can(ip) || (ip & 255) == 127 || !ip) return (ip & 255) == 127 || !ip ? -ECONNREFUSED : -ENETUNREACH; if (!(s->net = net_new(ip, port, 0))) return -ENOMEM; s->st = S_GOES; if (f->flags & 0x800) return -EINPROGRESS; return BLOCK;
on: if (s->net->st == N_ERR) { r = s->net->err; s->net->err = 0; return -(r ? r : ECONNREFUSED); } if (s->net->st < N_ON) return f->flags & 0x800 ? -EALREADY : BLOCK; if (s->st == S_GOES) { s->st = S_ON; return 0; } return -EISCONN;
}
typedef struct { u64 name; u32 nname, p1; u64 iov, niov, ctl, nctl; u32 fl, p2; } Mhdr;
static i64 sendmsg_(File *f, u64 a, int fl) {
    Mhdr h; File *w[MAXF]; int nf = 0, r, port = 0; u32 ip = 0; char p[108]; i64 q; if (!GET(h, a)) return -EFAULT; if ((r = vec_get(h.iov, h.niov))) return r; if (h.name && h.nname && !un(f) && (r = addr_get(h.name, h.nname, SK(f)->dom, p, &ip, &port))) return r;
    if (h.ctl && h.nctl >= 16) { u64 at = 0; if (h.nctl > 8192) return -EINVAL; while (at + 16 <= h.nctl) { struct { u64 len; int level, type; } c; int v[MAXF], i, n; if (!GET(c, h.ctl + at)) { close_them(w, nf); return -EFAULT; } if (c.len < 16 || c.len > h.nctl - at) { close_them(w, nf); return -EINVAL; } if (c.level == 1 && c.type == 1) { n = (int)((c.len - 16) / 4); if (n > MAXF - nf || !uget(cur->m, v, h.ctl + at + 16, n * 4)) { close_them(w, nf); return -EINVAL; } for (i = 0; i < n; i++) { File *g = fd_of(v[i]); if (!g) { close_them(w, nf); return -EBADF; } g->refs++; w[nf++] = g; } } at += (c.len + 7) & ~7ULL; } }
    if (nf && SK(f)->dom != 1) { close_them(w, nf); return -EINVAL; } q = send_(f, fl, w, nf, ip, port); if (q < 0 || (nf && !q && SK(f)->type == 1)) close_them(w, nf); return q;
}
static i64 recvmsg_(File *f, u64 a, int fl) {
    Mhdr h; File *w[MAXF]; int nf = 0, got = 0, r, i; i64 q; u64 c = 0; if (!GET(h, a)) return -EFAULT; if ((r = vec_get(h.iov, h.niov))) return r; q = recv_(f, fl, w, &nf, &got); if (q < 0) return q;
    if (SK(f)->passcred && SK(f)->dom == 1 && h.nctl >= 32) { struct { u64 len; int level, type, v[4]; } m; m.len = 28; m.level = 1; m.type = 2; m.v[0] = from_pid; m.v[1] = m.v[2] = 1000; m.v[3] = 0; if (PUT(h.ctl, m)) c = 32; }
    if (nf) { int v[MAXF], n = h.ctl && h.nctl >= c + 20 ? (int)((h.nctl - c - 16) / 4) : 0; struct { u64 len; int level, type; } m; if (n > nf) n = nf; for (i = 0; i < n; i++) { v[i] = fd_put(w[i], 0, fl & M_CLOEXEC); if (v[i] < 0) { n = i; break; } } if (n < nf) got |= M_CTRUNC; for (i = v[n > 0 ? n - 1 : 0] < 0 && n < nf ? n + 1 : n; i < nf; i++) if (w[i]) lx_close(w[i]); if (n) { m.len = 16 + n * 4; m.level = m.type = 1; if (!PUT(h.ctl + c, m) || !uput(cur->m, h.ctl + c + 16, v, n * 4)) return -EFAULT; c += (m.len + 7) & ~7ULL; if (c > h.nctl) c = h.nctl; } }
    if (h.name && h.nname) { u8 b[16]; memset(b, 0, 16); if (SK(f)->dom == 2) { b[0] = 2; *(u16 *)(b + 2) = sw((u16)SK(f)->port); memcpy(b + 4, &SK(f)->ip, 4); if (SK(f)->type == 2) *(u16 *)(b + 2) = sw((u16)SK(f)->fport), memcpy(b + 4, &SK(f)->fip, 4); if (!uput(cur->m, h.name, b, h.nname < 16 ? h.nname : 16)) return -EFAULT; h.nname = 16; } else if (SK(f)->dom == 16) { b[0] = 16; if (!uput(cur->m, h.name, b, h.nname < 12 ? h.nname : 12)) return -EFAULT; h.nname = 12; } else h.nname = 0; } h.nctl = c; h.fl = got | (fl & M_CLOEXEC); return PUT(a, h) ? q : -EFAULT;
}
static i64 getopt_(File *f, int lev, int o, u64 a, u64 an) {
    Sock *s = SK(f); int v = 0, n; if (!GET(n, an)) return -EFAULT; if (lev == 1) switch (o) { case 3: v = s->type; break; case 4: if (s->net) v = s->net->err, s->net->err = 0; break; case 7: case 8: v = CAP; break; case 16: v = s->passcred; break; case 17: { int c[3]; if (s->dom != 1 || !s->in) return -ENOTCONN; c[0] = s->peerpid ? s->peerpid : 1; c[1] = c[2] = 1000; n = n < 12 ? n : 12; return uput(cur->m, a, c, n) && PUT(an, n) ? 0 : -EFAULT; } case 30: v = s->st == S_LISTEN; break; case 38: v = s->dom != 2 ? 0 : s->type == 1 ? 6 : 17; break; case 39: v = s->dom; break; case 31: return -92; }
    else if (lev == 6 && o == 11) { u8 z[104]; memset(z, 0, sizeof z); z[0] = 1; if (n > 104) n = 104; return uput(cur->m, a, z, n) && PUT(an, n) ? 0 : -EFAULT; } else if (lev == 6 && o == 2) v = 1448; if (n > 4) n = 4; if (n < 0) return -EINVAL; return uput(cur->m, a, &v, n) && PUT(an, n) ? 0 : -EFAULT;
}
i64 sk_call(int nr, u64 a, u64 b, u64 c, u64 d, u64 e, u64 g) {
    File *f = 0; Sock *s = 0; int r; i64 q; char p[108], w[300]; u32 ip; int port;
    if (nr == 41 || nr == 53) { int type = (int)b & 15, fl = (int)b & 0x80800; if (a == 16 && nr == 41 && !c && (type == 2 || type == 3) && job[cur->job].desk) { static int no; if (!(f = sk_file(16, 2, fl))) return -ENOMEM; s = SK(f); if (!(s->in = chan_new())) return -ENOMEM; s->in->ends = 1; s->lport = 0x10000 + ++no; s->next = named; named = s; return fd_put(f, 0, fl & 0x80000); }
        if (a != 1 && a != 2) return -EAFNOSUPPORT; if (nr == 53 && a != 1) return -EOPNOTSUPP; if (type != 1 && type != 2 && !(type == 5 && a == 1)) return -94; if (a == 2 && c && c != 6 && c != 17) return -93;
        if (nr == 41) { if (!(f = sk_file((int)a, type, fl))) return -ENOMEM; return fd_put(f, 0, fl & 0x80000); }
        { File *x = sk_file(1, type, fl), *y = sk_file(1, type, fl); int v[2]; if (!x || !y) return -ENOMEM; SK(x)->in = SK(y)->out = chan_new(); SK(x)->out = SK(y)->in = chan_new(); SK(x)->st = SK(y)->st = S_ON; SK(x)->peerpid = SK(y)->peerpid = cur->pid; if ((v[0] = fd_put(x, 0, fl & 0x80000)) < 0) { lx_close(y); return v[0]; } if ((v[1] = fd_put(y, 0, fl & 0x80000)) < 0) { fd_close(v[0]); return v[1]; } return PUT(d, v) ? 0 : -EFAULT; } }
    if (!(f = fd_of((int)a))) return -EBADF; if (f->kind != F_SOCK) return -88; s = SK(f);
    switch (nr) {
    case 42: return connect_(f, b, c);
    case 43: d = 0; case 288: { File *n; if (s->st != S_LISTEN) return -EINVAL; if (!s->nwait) return later(f, 0); n = s->wait[0]; memmove(s->wait, s->wait + 1, --s->nwait * 8); n->flags |= (int)d & 0x800; if ((r = addr_put(b, c, s->dom, "", SK(n)->ip, SK(n)->port))) return r; return fd_put(n, 0, d & 0x80000); }
    case 44: vv.v[0].a = b; vv.v[0].n = vv.all = c; vv.n = 1; if (c > 1u << 30) return -EMSGSIZE; ip = 0; port = 0; if (e && g && !un(f) && (r = addr_get(e, g, s->dom, p, &ip, &port))) return r; return send_(f, (int)d, 0, 0, ip, port);
    case 45: { File *x[MAXF]; int nf, got; if (c > 1u << 30) c = 1u << 30; vv.v[0].a = b; vv.v[0].n = vv.all = c; vv.n = 1; q = recv_(f, (int)d, x, &nf, &got); close_them(x, nf); if (q >= 0 && e && (r = s->dom == 16 ? addr_put(e, g, 16, 0, 0, 0) : addr_put(e, g, s->dom, "", s->type == 2 ? s->fip : s->ip, s->type == 2 ? s->fport : s->port))) return r; return q; }
    case 46: return sendmsg_(f, b, (int)c); case 47: return recvmsg_(f, b, (int)c);
    case 307: { int i; for (i = 0; i < (int)c && i < 64; i++) { u32 k; q = sendmsg_(f, b + i * 64, (int)d); if (q < 0) return i ? i : q; k = (u32)q; if (!PUT(b + i * 64 + 56, k)) return -EFAULT; } return i; } case 299: { int i; for (i = 0; i < (int)c && i < 64; i++) { u32 k; q = recvmsg_(f, b + i * 64, (int)d | (i ? M_DONTWAIT : 0)); if (q < 0) return i ? i : q; k = (u32)q; if (!PUT(b + i * 64 + 56, k)) return -EFAULT; } return i; }
    case 48: if (s->dom == 16) return -EOPNOTSUPP; if (b > 2) return -EINVAL; if (un(f)) { if (!s->in) return -ENOTCONN; if (b != 0) s->out->writers = s->out->readers ? 0 : s->out->writers; if (b != 1) s->shut_r = 1; s->out->moved++; } else { if (!s->net) return -ENOTCONN; if (b != 0) s->net->shut = 1, lx_work++; if (b != 1) s->shut_r = 1; } lx_poke(0); return 0;
    case 49: { u64 no = 0; if (s->dom == 16) { if ((r = addr_get(b, c, 16, p, &ip, &port))) return r; s->port = (int)ip; return 0; } if (s->dom == 2) { if ((r = addr_get(b, c, 2, p, &ip, &port))) return r; if (s->lport) return -EINVAL; if (ip && (ip & 255) != 127 && ip != net.ip) return -99; if (port && port < 1024) return -EACCES; if (port && port_used(port, s->type)) return -EADDRINUSE; s->lip = ip; s->lport = port ? port : free_port(s->type); s->next = named; named = s; s->st = S_BOUND; return 0; } if ((r = addr_get(b, c, 1, p, 0, 0))) return r; if (s->st != S_NEW || !p[0]) return -EINVAL; if (!whole(p, w)) { if ((r = (int)lx_sock(w, &no))) return r; } else { Sock *l; for (l = named; l; l = l->next) if (!l->no && !strcmp(l->name, p)) return -EADDRINUSE; } s->no = no; snprintf(s->name, 108, "%s", p); s->next = named; named = s; s->st = S_BOUND; return 0; }
    case 50: if (s->type == 2) return -EOPNOTSUPP; if (s->dom == 2) { if (s->st == S_NEW) s->lport = free_port(1), s->next = named, named = s, s->st = S_BOUND; if (s->st == S_BOUND) s->loc = 1; } /* only programs in here can come */ if (s->st != S_BOUND && s->st != S_LISTEN) return -EINVAL; s->st = S_LISTEN; return 0;
    case 51: if (s->dom == 16) return addr_put(b, c, 16, 0, (u32)s->port, s->lport); if (s->dom == 1) return addr_put(b, c, 1, s->name, 0, 0); if (s->lport && !s->net) return addr_put(b, c, 2, 0, s->loc && s->in ? 0x0100007F : s->lip, s->lport); return addr_put(b, c, 2, 0, s->ip ? net_mine(s->ip) : 0, s->net ? s->net->lport : s->ip ? 60000 : 0); case 52: if (un(f) ? !s->in : !s->ip) return -ENOTCONN; return addr_put(b, c, s->dom, s->peer, s->ip, s->port);
    case 54: if (b == 17) return -92; /* no datagrams glued together, which QUIC asks for */ if (b == 1 && c == 16) { int v; if (!GET(v, d)) return -EFAULT; s->passcred = v != 0; } return 0; case 55: return getopt_(f, (int)b, (int)c, d, e);
    } return -ENOSYS;
}

/* ---- with the main core: keys, the picture, the clipboard ---- */
#include "fox.h"
FoxDesk fox_[DESKS]; static FoxPic pics[DESKS][4]; static int npic[DESKS]; volatile int fox_lock; static u64 beat[DESKS]; int xchg_(volatile int *p, int v); void pause_(void); void kbd_keymap(char *o, int n); extern int card_mhz;
#define FD (&fox_[wl_on])
void wlx_copied(const char *mime, const void *d, u32 n) { FoxClip *o = &FD->out; u8 *p; if (o->n || !(p = malloc(n + 1))) return; memcpy(p, d, n); p[n] = 0; snprintf(o->mime, sizeof o->mime, "%s", mime); o->d = p; o->n = n; lx_work++; }
/* The main core reads the picture while it changes its size, or a window comes or goes. So the old one stays for half a second, and where the windows are in it is said together with it */
static struct { u32 *p; u64 at; } olds[32]; static void olds_go(u64 now) { int i; for (i = 0; i < 32; i++) if (olds[i].p && now >= olds[i].at) free(olds[i].p), olds[i].p = 0; }
void wlx_old(u32 *p) { int i, k = 0; u64 t = now_ns(); olds_go(t); for (i = 0; i < 32; i++) { if (!olds[i].p) { k = i; break; } if (olds[i].at < olds[k].at) k = i; } free(olds[k].p); olds[k].p = p; olds[k].at = t + 500000000; }
static void show(void) { FoxPic *p; int i, same = 1; if ((p = FD->pic) && p->px == wl_pic) { for (i = 0; i < WL_VIEWS; i++) same &= p->v[i].on == wl_views[wl_on][i].on; if (same) return; } p = &pics[wl_on][++npic[wl_on] & 3]; p->px = wl_pic; p->w = wl_w; p->h = wl_h; for (i = 0; i < WL_VIEWS; i++) { WlView *v = &wl_views[wl_on][i]; p->v[i].on = v->on; p->v[i].y = v->y; p->v[i].w = v->w; p->v[i].h = v->h; } FD->pic = p; lx_work++; }
/* somebody wants pictures there: from now on programs can connect */
char *kbd_keymap_all(int norwegian); int kbd_layout_no(void), kbd_layout_mac(void); extern int wl_mac; static void desk_up(void) { char km[300], *all = 0; if (wl_up[wl_on] || !FD->w) return; kbd_keymap(km, sizeof km); wl_mac = kbd_layout_mac(); if (wl_on || wl_mac) all = kbd_keymap_all(kbd_layout_no() + wl_mac); wl_start(FD->w, FD->h, card_mhz, all ? all : km); wl_screen(FD->sw, FD->sh); free(all); wl_up[wl_on] = 1; show(); FD->er = FD->ew; }
void sk_start(void) { int d; memset(wl_up, 0, sizeof wl_up); if (lx_sock("/run/user/1000/wayland-0", &wl_no)) wl_no = 0; if (wl_no) for (d = 0; d < DESKS; d++) wl_use(d), desk_up(); wl_use(0); }
void sk_end(void) { int i; for (i = 0; i < 32; i++) if (wls[i].c) { wl_gone(wls[i].c); wls[i].c = 0; chan_put(wls[i].in, 1); chan_put(wls[i].out, 0); } for (i = 0; i < DESKS; i++) fox_[i].pic = 0, fox_[i].windows = 0; wl_stop(); memset(wl_up, 0, sizeof wl_up); for (i = 0; i < NNET; i++) if (nets[i]) nets[i]->want = W_CLOSE; named = 0; }
int lx_end_games(void); static void event(FoxEv *v) { switch (v->what) { case FE_KEY: wl_key(v->a, v->b); break; case FE_MOVE: wl_move(v->a, v->b, v->c, v->d); break; case FE_BUTTON: wl_button(v->a, v->b); break; case FE_WHEEL: wl_wheel(0, v->a, v->b); break; case FE_FINGER: wl_finger(v->a, v->b, v->c, v->d); break; case FE_FOCUS: wl_focus(v->a); break; case FE_LEAVE: wl_leave(); break; case FE_SIZE: wl_rate(card_mhz); wl_resize(v->c, v->a, v->b); break; case FE_CLOSE: if (v->b) lx_end_games(); else wl_close_top(v->a); break; case FE_FRONT: wl_front(v->a); break; case FE_FIRST: wl_first(v->a); break; case FE_GAME: wl_game(v->a, v->b, v->c); break; case FE_CLIP: { FoxClip *c = &FD->in; if (c->n) wl_copy(c->mime, c->d, c->n), free(c->d), c->d = 0, c->n = 0; break; } } }
/* how evenly the pictures come, for "browser report" (all under the lock but fm_shown): how long after the one before, how long Firefox needs from the moment it may draw, and how long until it is on the screen */
static u32 fm_n, fm_gap[6], fm_ndraw; static u64 fm_last, fm_long, fm_ask, fm_draw, fm_drawtop; volatile u64 fm_at; volatile u32 fm_shows; volatile u64 fm_show, fm_showtop;
static void fm_news(void) { u64 t = now_ns(), g = (t - fm_last) / 1000000; if (fm_last && g < 1000) { fm_gap[g < 12 ? 0 : g < 21 ? 1 : g < 29 ? 2 : g < 45 ? 3 : g < 70 ? 4 : 5]++; if (t - fm_last > fm_long) fm_long = t - fm_last; } fm_last = t; fm_n++; if (fm_ask) { g = t - fm_ask; fm_ask = 0; if (g < 1000000000) { fm_draw += g; fm_ndraw++; if (g > fm_drawtop) fm_drawtop = g; } } if (!fm_at) fm_at = t; }
void fm_shown(void) { u64 a = fm_at, t; if (!a) return; fm_at = 0; t = now_ns(); if (t < a) return; t -= a; fm_show += t; fm_shows++; if (t > fm_showtop) fm_showtop = t; }      /* main: it is on the screen */
int lx_film(char *o, int n) {
    int k; if (!fm_n) return 0; k = snprintf(o, n, "%u pictures; ms after the one before: 0-11 %u, 12-20 %u, 21-28 %u, 29-44 %u, 45-69 %u, 70+ %u, longest %d. Firefox needs %d ms for one, at most %d; to the screen %d ms, at most %d\n", fm_n, fm_gap[0], fm_gap[1], fm_gap[2], fm_gap[3], fm_gap[4], fm_gap[5], (int)(fm_long / 1000000), fm_ndraw ? (int)(fm_draw / fm_ndraw / 1000000) : 0, (int)(fm_drawtop / 1000000), fm_shows ? (int)(fm_show / fm_shows / 1000000) : 0, (int)(fm_showtop / 1000000));
    fm_n = fm_ndraw = fm_shows = 0; memset(fm_gap, 0, sizeof fm_gap); fm_long = fm_draw = fm_drawtop = fm_show = fm_showtop = 0; return k;
}
static void sk_chores_(u64 now, u64 *next);
void sk_chores(u64 now, u64 *next) { static int in; if (in) { u64 t = now + 1000000; if (!*next || t < *next) *next = t; return; } in = 1; sk_chores_(now, next); in = 0; }      /* the lock may be open in there for a while, but only one helper does it at a time */
static void sk_chores_(u64 now, u64 *next) {
    static u32 seen; extern u32 lx_gen(void); int y0, y1, any = 0, d; const char *t; nl_news(); if (!wl_no) return;
    for (d = 0; d < DESKS; d++) { wl_use(d); desk_up(); if (wl_up[d]) while (FD->er != FD->ew) { event(&FD->ev[FD->er % FOXEV]); FD->er++; any = 1; } } if (lx_gen() != seen || any) { wl_pump(); seen = lx_gen(); }
    olds_go(now); for (d = 0; d < DESKS; d++) {
        FoxDesk *f = &fox_[d]; int i; if (!wl_up[d]) continue; wl_use(d); show();
        if (now >= beat[d]) { u64 per = (u64)(f->every > 0 ? f->every : 16667) * 1000; beat[d] = now - beat[d] < per ? beat[d] + per : now + per; if (wl_tick()) { if (!d && !fm_ask) fm_ask = now_ns(); wl_pump(); wl_use(d); seen = lx_gen(); } } if (f->windows != wl_windows()) f->windows = wl_windows(), lx_work++; if (f->windows && (!*next || beat[d] < *next)) *next = beat[d];
        if (strcmp(t = wl_title(), f->title)) { while (xchg_(&fox_lock, 1)) pause_(); snprintf(f->title, sizeof f->title, "%s", t); f->titles++; xchg_(&fox_lock, 0); lx_work++; }
        for (i = 0; i < WL_VIEWS; i++) if (strcmp(wl_views[d][i].title, f->names[i])) { while (xchg_(&fox_lock, 1)) pause_(); snprintf(f->names[i], 80, "%s", wl_views[d][i].title); f->titles++; xchg_(&fox_lock, 0); lx_work++; }
        if (f->held != wl_held()) { f->held = wl_held(); if (d) klog("programs: desk %d: the pointer is %s%s\n", d, (f->held & 3) == 1 ? "held by a program, which hears how far the hand goes" : f->held & 3 ? "kept in a window" : "free", f->held & 4 ? ", and hidden" : ""); lx_work++; }
        for (i = 0; i < WL_VIEWS; i++) if (f->games[i] != wl_views[d][i].game) f->games[i] = wl_views[d][i].game, lx_work++;
        show(); if (wl_news(&y0, &y1)) { while (xchg_(&fox_lock, 1)) pause_(); if (f->y0 >= f->y1) f->y0 = y0, f->y1 = y1; else { if (y0 < f->y0) f->y0 = y0; if (y1 > f->y1) f->y1 = y1; } f->drawn++; if (!d) fm_news(); xchg_(&fox_lock, 0); lx_work++; }
    }
    wl_use(0);
}

/* ---- the internet, from the main core ---- */
int fw_call(u32 ip, int port); Tcp *tcp_begin(u32 ip, int port); int tcp_state(Tcp *t), tcp_push(Tcp *t, const void *d, int n), tcp_pull(Tcp *t, void *d, int n), tcp_room(Tcp *t), tcp_ended(Tcp *t), tcp_idle(Tcp *t); void tcp_close(Tcp *t), tcp_fin(Tcp *t); int udp_ask(int sp, const void *d, int n);
int udp_to(u32 ip, int sp, int dp, const void *d, int n);
/* a datagram for one of ours (net.c). src 0: from the name server */
int lxnet_udp(u32 src, int sp, int port, const u8 *p, int len) { int i; for (i = 0; i < NNET; i++) { Net_ *n = nets[i]; if (n && n->udp && n->want == W_OPEN && n->lport == port) { Dgram h; u8 b[1510]; if (len > 1500 || NRX - (n->rw - n->rr) < (u32)len + 8) return 1; h.n = (u16)len; h.port = (u16)sp; h.ip = src; memcpy(b, &h, 8); memcpy(b + 8, p, len); ring_in(n->rx, NRX, &n->rw, n->rr, b, len + 8); lx_wake(); return 1; } } return 0; }
int lxnet_open(void) { int i, n = 0; for (i = 0; i < NNET; i++) n += nets[i] != 0; return n; }
u64 lxnet_in, lxnet_out; static u64 moved_at; void lxnet_moved(void) { moved_at = ticks_ms(); } int lxnet_busy(void) { return moved_at && ticks_ms() - moved_at < 300; }      /* pages are coming: the main core looks after the network every millisecond */
/* Datagrams. A call measures by how evenly they arrive how much the line can carry, and sends less when they come in clumps. So they also go out between the rows while a large picture is drawn (flush_one in screen.c): a game keeps the
 * main core busy for many milliseconds, a hundred times a second. late_: how long the first of each clump has waited, in microseconds, for cast.c to tell */
static int in_pump; u32 late_n, late_most; u64 late_sum; int net_inside(void);
static void udp_out(Net_ *n) { static u8 b[1600]; if (n->tw != n->tr && n->first) { u64 w = (now_ns() - n->first) / 1000; late_n++; late_sum += w; if (w > late_most) late_most = (u32)w; } while (n->tw != n->tr) { Dgram h; moved_at = ticks_ms(); ring_out(n->tx, NTX, n->tw, &n->tr, (u8 *)&h, 8); if (h.n > sizeof b) { n->tr = n->tw; break; } ring_out(n->tx, NTX, n->tw, &n->tr, b, h.n); if (h.port == 53) udp_ask(n->lport, b, h.n); else if (fw_talk(h.ip, h.port, n->lport)) udp_to(h.ip, n->lport, h.port, b, h.n); } }
void lxnet_burst(void) { static u64 last; u64 t; int i; if (in_pump || thread_id() || net_inside() || (t = now_ns()) - last < 300000) return; last = t; in_pump = 1; for (i = 0; i < NNET; i++) if (nets[i] && nets[i]->udp && nets[i]->want == W_OPEN && nets[i]->tw != nets[i]->tr) udp_out(nets[i]); in_pump = 0; }
void lxnet_pump(void) {
    static u8 b[16384]; int i, k, woke = 0; if (in_pump) return; in_pump = 1;
    for (i = 0; i < NNET; i++) {
        Net_ *n = nets[i]; int st; if (!n) continue; if (n->want == W_CLOSE) { if (n->t && tcp_state(n->t) == 2 && (n->tw != n->tr || !tcp_idle(n->t)) && ticks_ms() - (n->at ? n->at : (n->at = ticks_ms())) < 5000) ; else { if (n->t) tcp_close(n->t); nets[i] = 0; free(n->rx); free(n->tx); free(n); continue; } }
        if (n->udp) { udp_out(n); continue; }
        if (!n->t) { char why[100]; moved_at = ticks_ms(); if (n->st != N_NEW) continue; if (!net_can(n->ip) || !((n->call && fw_call(n->ip, n->port)) || fw_ask(6, n->ip, n->port, why, sizeof why)) || !(n->t = tcp_begin(n->ip, n->port))) { n->err = !net_can(n->ip) ? ENETUNREACH : EACCES; n->st = N_ERR; woke = 1; continue; } n->st = N_GOES; n->at = 0; }
        st = tcp_state(n->t); if (n->st == N_GOES && st != 1) { n->st = st == 2 ? N_ON : N_ERR; if (st != 2) n->err = st < 0 ? ECONNREFUSED : ETIMEDOUT; woke = 1; }
        if (n->st == N_ON || n->want == W_CLOSE) {
            while (n->tw != n->tr && (k = tcp_room(n->t)) > 0) { u32 r = n->tr; if (k > (int)sizeof b) k = sizeof b; k = (int)ring_out(n->tx, NTX, n->tw, &r, b, k); if (tcp_push(n->t, b, k) != k) break; n->tr = r; lxnet_out += k; woke = 1; } if (n->shut == 1 && n->tw == n->tr) n->shut = 2, tcp_fin(n->t);
            while ((k = NRX - (int)(n->rw - n->rr)) > 0 && (k = tcp_pull(n->t, b, k < (int)sizeof b ? k : (int)sizeof b)) > 0) ring_in(n->rx, NRX, &n->rw, n->rr, b, k), lxnet_in += k, woke = 1;
            if (!n->eof && tcp_ended(n->t)) n->eof = 1, woke = 1; if (n->st == N_ON && st != 2 && tcp_ended(n->t)) { if (st < 0) n->err = ECONNRESET; n->st = N_GONE; woke = 1; } }
    }
    if (woke) moved_at = ticks_ms(), lx_wake(); in_pump = 0;
}
