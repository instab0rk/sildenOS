/* The shared memory, semaphores and messages of System V (shmget, semget, msgget) for the programs of lx.c. X11 passes pictures through such memory, Steam's programs find each other with such
 * semaphores. A thing has a key, which programs agree on, and a number; it stays until somebody removes it, or no program is left at all. All programs are the same user, so rights are only noted.
 * The numbers count on, so that an old one does not mean a new thing. */
#include "lx.h"
enum { NTHING = 256, NSEM = 4096, MAXVAL = 32767, MSGMAX = 65536, ENOMSG = 42, EIDRM = 43, EFBIG = 27, E2B = 7 };
typedef struct Msg { struct Msg *next; i64 type; u64 n; u8 b[1]; } Msg;
typedef struct { int kind, gone, desk, id, key, mode, cpid, lpid, n; u64 size; i64 t1, t2, ct; Node *mem; struct { u16 v; int pid; } *s; Msg *q; u64 bytes; u32 at; } Thing;      /* kind: 'm', 's' or 'q'. gone: removed, but still in use (memory) */
static Thing th_[NTHING]; static int last_; typedef struct Undo { struct Undo *next; int pid, id, k, adj; } Undo; static Undo *undo; static i64 now_s(void) { return lx_wall0 / 1000 + (i64)(lx_ns() / 1000000000); }
int lx_desk(void);
static Thing *any(int kind, int id) { Thing *t; if (id < 0) return 0; t = &th_[id % NTHING]; return t->kind == kind && t->id == id ? t : 0; }
static int seen(Thing *t) { int d = lx_desk(); return !d || t->desk == d; }      /* as in lx_apart(): Discord and Steam only have their own */
static Thing *thing(int kind, int id) { Thing *t = any(kind, id); return t && seen(t) ? t : 0; }
static int uses(Node *n) { Mm *m; int i, c = 0; for (m = mm_first; m; m = m->nx) for (i = 0; i < m->nv; i++) if (m->v[i].node == n && m->v[i].flags & 1) c++; return c; }
static void away(Thing *t) { Undo **u, *x; Msg *m; if (t->mem) node_put(t->mem); free(t->s); while ((m = t->q)) t->q = m->next, free(m); for (u = &undo; (x = *u); ) if (x->id == t->id) *u = x->next, free(x); else u = &x->next; memset(t, 0, sizeof *t); lx_poke(0); }
/* memory that was removed goes with the last program that has it. A part that was cut out of it counts as one more */
static void sweep(void) { int i; for (i = 0; i < NTHING; i++) if (th_[i].kind == 'm' && th_[i].gone && !uses(th_[i].mem)) away(&th_[i]); }
static i64 get(int kind, int key, int fl, Thing **o) {
    int i, f = -1; sweep(); *o = 0; for (i = 0; i < NTHING; i++) { if (!th_[i].kind) { if (f < 0) f = i; } else if (key && th_[i].kind == kind && th_[i].key == key && !th_[i].gone && seen(&th_[i])) { *o = &th_[i]; return (fl & 03000) == 03000 ? -EEXIST : th_[i].id; } }
    if (key && !(fl & 01000)) return -ENOENT; if (f < 0) return -28; last_ = last_ < 0x7FFF00 ? last_ + 1 : 1; memset(&th_[f], 0, sizeof th_[f]); th_[f].kind = kind; th_[f].key = key; th_[f].id = last_ * NTHING + f; th_[f].mode = fl & 0777; th_[f].cpid = cur->pid; th_[f].desk = lx_desk(); th_[f].ct = now_s(); *o = &th_[f]; return -1000;
}
typedef struct { int key; u32 uid, gid, cuid, cgid, mode; u16 seq, pad; u64 r1, r2; } Perm; static void perm(Thing *t, Perm *p) { memset(p, 0, sizeof *p); p->key = t->key; p->uid = p->gid = p->cuid = p->cgid = 1000; p->mode = t->mode | (t->gone ? 01000 : 0); p->seq = (u16)(t->id / NTHING); }

/* ---- memory ---- */
static i64 shm_get(int key, u64 size, int fl) {
    Thing *t; i64 r = get('m', key, fl, &t); if (r != -1000) return r >= 0 && size > t->size ? -EINVAL : r; if (!size || size > sys.mem_total) { memset(t, 0, sizeof *t); return -EINVAL; } if (!(t->mem = mem_node())) { memset(t, 0, sizeof *t); return -ENOMEM; } t->size = size; t->mem->size = (size + 4095) & ~4095ULL; return t->id;
}
static i64 shm_at(int id, u64 a, int fl) {
    Thing *t = thing('m', id); u64 r, n; int i; if (!t) return -EINVAL; n = t->mem->size; if (a & 4095) { if (!(fl & 020000)) return -EINVAL; a &= ~4095ULL; } if (a) { if (a < 0x10000 || a + n > UTOP || a + n < a) return -EINVAL; if (!(fl & 040000)) for (i = 0; i < cur->m->nv; i++) if (cur->m->v[i].s < a + n && cur->m->v[i].e > a) return -EINVAL; }
    r = mm_map(cur->m, a, n, 1 | (fl & 010000 ? 0 : 2) | (fl & 0100000 ? 4 : 0), 1, t->mem, 0); if (!r) return -ENOMEM; t->lpid = cur->pid; t->t1 = now_s(); return (i64)r;
}
static i64 shm_dt(u64 a) { Vma *v = mm_at(cur->m, a); int i; Node *n; u64 e; if (!v || v->s != a || !v->node || v->off) return -EINVAL; n = v->node; for (i = 0; i < NTHING && th_[i].mem != n; i++); if (i == NTHING) return -EINVAL; e = a + n->size; th_[i].lpid = cur->pid; th_[i].t2 = now_s();
    for (;;) { int k = mm_after(cur->m, a); v = &cur->m->v[k]; if (k >= cur->m->nv || v->s >= e) break; { u64 q = v->e; if (v->node == n && v->flags & 1) if (!mm_unmap(cur->m, v->s, v->e)) return -ENOMEM; a = q; } } sweep(); return 0; }
static i64 shm_ctl(int id, int cmd, u64 a) {
    Thing *t; struct { Perm p; u64 size; i64 at, dt, ct; int cpid, lpid; u64 n, r1, r2; } d; cmd &= 0xFF; if (cmd == 3) { u64 z[5] = { sys.mem_total, 1, NTHING, NTHING, sys.mem_total >> 12 }; return uput(cur->m, a, z, 40) ? NTHING - 1 : -EFAULT; } if (cmd == 14) { u64 z[7]; int i; memset(z, 0, sizeof z); for (i = 0; i < NTHING; i++) if (th_[i].kind == 'm') (*(int *)z)++, z[1] += th_[i].mem->size >> 12; return uput(cur->m, a, z, 48) ? NTHING - 1 : -EFAULT; }
    if (cmd == 13 || cmd == 15) { if (id < 0 || id >= NTHING || th_[id].kind != 'm' || !seen(&th_[id])) return -EINVAL; t = &th_[id]; } else if (!(t = thing('m', id))) return -EINVAL;
    switch (cmd) { case 0: t->gone = 1; t->key = 0; sweep(); return 0; case 1: if (!uget(cur->m, &d.p, a, sizeof d.p)) return -EFAULT; t->mode = d.p.mode & 0777; t->ct = now_s(); return 0; case 11: case 12: return 0;
    case 2: case 13: case 15: memset(&d, 0, sizeof d); perm(t, &d.p); d.size = t->size; d.at = t->t1; d.dt = t->t2; d.ct = t->ct; d.cpid = t->cpid; d.lpid = t->lpid; d.n = uses(t->mem); return !uput(cur->m, a, &d, sizeof d) ? -EFAULT : cmd == 2 ? 0 : t->id; } return -EINVAL;
}

/* ---- semaphores ---- */
static i64 sem_get(int key, int n, int fl) { Thing *t; i64 r; if (n < 0 || n > NSEM) return -EINVAL; r = get('s', key, fl, &t); if (r != -1000) return r >= 0 && n > t->n ? -EINVAL : r; if (!n || !(t->s = calloc(n, sizeof *t->s))) { memset(t, 0, sizeof *t); return n ? -ENOMEM : -EINVAL; } t->n = n; return t->id; }
/* what a process has taken "with undo" comes back when it ends, however it ends */
static void owe(int id, int k, int adj) { Undo *u; for (u = undo; u; u = u->next) if (u->pid == cur->pid && u->id == id && u->k == k) { u->adj += adj; return; } if (!(u = calloc(1, sizeof *u))) return; u->pid = cur->pid; u->id = id; u->k = k; u->adj = adj; u->next = undo; undo = u; }
static i64 sem_op(int id, u64 a, u64 n) {
    struct { u16 k; i16 op, fl; } o[64]; int v[64], i, j; Thing *t = thing('s', id); if (!t) return cur->first ? -EINVAL : -EIDRM; if (!n) return -EINVAL; if (n > 64) return -E2B; if (!uget(cur->m, o, a, n * 6)) return -EFAULT;      /* all of them, or none */
    for (i = 0; i < (int)n; i++) { if (o[i].k >= t->n) return -EFBIG; v[i] = t->s[o[i].k].v; for (j = 0; j < i; j++) if (o[j].k == o[i].k) v[i] = v[j]; if (o[i].op ? v[i] + o[i].op < 0 : v[i] != 0) return o[i].fl & 04000 ? -EAGAIN : cur->until && now_ns() >= cur->until ? -EAGAIN : BLOCK; v[i] += o[i].op; if (v[i] > MAXVAL) return -ERANGE; }
    for (i = 0; i < (int)n; i++) { t->s[o[i].k].v = (u16)v[i]; t->s[o[i].k].pid = cur->pid; if (o[i].fl & 010000 && o[i].op) owe(id, o[i].k, -o[i].op); if (o[i].op) lx_poke(&t->at); } t->t1 = now_s(); return 0;
}
static int waits_for(Thing *t, int k, int zero) { int c = 0, i; Th *q; extern Th *th_nr(int i); struct { u16 k; i16 op, fl; } o; for (i = 0; i < NTH; i++) if ((q = th_nr(i)) && q->state == 2 && (q->sys == 65 || q->sys == 220) && (int)q->c.rdi == t->id && uget(q->m, &o, q->c.rsi, 6) && o.k == k && (o.op == 0) == zero) c++; return c; }
static i64 sem_ctl(int id, int k, int cmd, u64 a) {
    Thing *t; Undo *u; int i; struct { Perm p; i64 ot, r1, ct, r2; u64 n, r3, r4; } d; cmd &= 0xFF; if (cmd == 3 || cmd == 19) { int z[10] = { 0, NTHING, NSEM * 8, NSEM * 8, NSEM, 64, 64, 0, MAXVAL, MAXVAL }; return uput(cur->m, a, z, 40) ? NTHING - 1 : -EFAULT; }
    if (cmd == 18 || cmd == 20) { if (id < 0 || id >= NTHING || th_[id].kind != 's' || !seen(&th_[id])) return -EINVAL; t = &th_[id]; } else if (!(t = thing('s', id))) return -EINVAL; if ((cmd == 11 || cmd == 12 || cmd == 14 || cmd == 15 || cmd == 16) && (k < 0 || k >= t->n)) return -EINVAL;
    switch (cmd) { case 0: away(t); return 0; case 1: if (!uget(cur->m, &d.p, a, sizeof d.p)) return -EFAULT; t->mode = d.p.mode & 0777; t->ct = now_s(); return 0;
    case 2: case 18: case 20: memset(&d, 0, sizeof d); perm(t, &d.p); d.ot = t->t1; d.ct = t->ct; d.n = t->n; return !uput(cur->m, a, &d, sizeof d) ? -EFAULT : cmd == 2 ? 0 : t->id;
    case 11: return t->s[k].pid; case 12: return t->s[k].v; case 13: for (i = 0; i < t->n; i++) if (!uput(cur->m, a + i * 2, &t->s[i].v, 2)) return -EFAULT; return 0; case 14: case 15: return waits_for(t, k, cmd == 15);
    case 16: if (a > MAXVAL) return -ERANGE; t->s[k].v = (u16)a; t->s[k].pid = cur->pid; for (u = undo; u; u = u->next) if (u->id == t->id && u->k == k) u->adj = 0; t->ct = now_s(); lx_poke(&t->at); return 0;
    case 17: { u16 v; for (i = 0; i < t->n; i++) { if (!uget(cur->m, &v, a + i * 2, 2)) return -EFAULT; if (v > MAXVAL) return -ERANGE; t->s[i].v = v; t->s[i].pid = cur->pid; } for (u = undo; u; u = u->next) if (u->id == t->id) u->adj = 0; t->ct = now_s(); lx_poke(&t->at); return 0; } } return -EINVAL;
}

/* ---- messages ---- */
static i64 msg_get(int key, int fl) { Thing *t; i64 r = get('q', key, fl, &t); return r != -1000 ? r : t->id; }
static i64 msg_snd(int id, u64 a, u64 n, int fl) { Thing *t = thing('q', id); Msg *m, **q; i64 ty; if (!t) return cur->first ? -EINVAL : -EIDRM; if (n > MSGMAX) return -EINVAL; if (!GET(ty, a)) return -EFAULT; if (ty < 1) return -EINVAL; if (t->bytes + n > MSGMAX * 4 || t->n >= 4096) return fl & 04000 ? -EAGAIN : BLOCK;
    if (!(m = malloc(sizeof *m + n))) return -ENOMEM; if (!uget(cur->m, m->b, a + 8, n)) { free(m); return -EFAULT; } m->type = ty; m->n = n; m->next = 0; for (q = &t->q; *q; q = &(*q)->next); *q = m; t->bytes += n; t->n++; t->lpid = cur->pid; t->t1 = now_s(); lx_poke(&t->at); return 0; }
static i64 msg_rcv(int id, u64 a, u64 n, i64 ty, int fl) {
    Thing *t = thing('q', id); Msg **q, **b = 0, *m; if (!t) return cur->first ? -EINVAL : -EIDRM; for (q = &t->q; *q; q = &(*q)->next) { i64 k = (*q)->type; if (!ty) { b = q; break; } if (ty > 0 ? fl & 020000 ? k != ty : k == ty : k <= -ty && (!b || k < (*b)->type)) { b = q; if (ty > 0) break; } } if (!b) return fl & 04000 ? -ENOMSG : BLOCK;
    m = *b; if (m->n > n && !(fl & 010000)) return -E2B; if (n > m->n) n = m->n; if (!PUT(a, m->type) || !uput(cur->m, a + 8, m->b, n)) return -EFAULT; *b = m->next; t->bytes -= m->n; t->n--; free(m); t->cpid = cur->pid; t->t2 = now_s(); lx_poke(&t->at); return (i64)n;
}
static i64 msg_ctl(int id, int cmd, u64 a) { Thing *t; struct { Perm p; i64 st, rt, ct; u64 by, n, max; int ls, lr; u64 r1, r2; } d; cmd &= 0xFF; if (!(t = thing('q', id))) return -EINVAL;
    switch (cmd) { case 0: away(t); return 0; case 1: if (!uget(cur->m, &d.p, a, sizeof d.p)) return -EFAULT; t->mode = d.p.mode & 0777; t->ct = now_s(); return 0; case 2: memset(&d, 0, sizeof d); perm(t, &d.p); d.st = t->t1; d.rt = t->t2; d.ct = t->ct; d.by = t->bytes; d.n = t->n; d.max = MSGMAX * 4; d.ls = t->lpid; d.lr = t->cpid; return uput(cur->m, a, &d, sizeof d) ? 0 : -EFAULT; } return -EINVAL; }

i64 ipc_call(int nr, u64 a, u64 b, u64 c, u64 d, u64 e) {
    switch (nr) { case 29: return shm_get((int)a, b, (int)c); case 30: return shm_at((int)a, b, (int)c); case 31: return shm_ctl((int)a, (int)b, c); case 67: return shm_dt(a); case 64: return sem_get((int)a, (int)b, (int)c); case 65: case 220: return sem_op((int)a, b, c); case 66: return sem_ctl((int)a, (int)b, (int)c, d);
    case 68: return msg_get((int)a, (int)b); case 69: return msg_snd((int)a, b, c, (int)d); case 70: return msg_rcv((int)a, b, c, (i64)d, (int)e); case 71: return msg_ctl((int)a, (int)b, c); } return -ENOSYS;
}
u32 ipc_at(int id) { Thing *t = id < 0 ? 0 : &th_[id % NTHING]; return t && t->id == id ? t->at : 0; }
/* a process has ended; pid 0: all have */
void ipc_end(int pid) { Undo **u, *x; Thing *t; int i, v; for (u = &undo; (x = *u); ) if (x->pid == pid || !pid) { if (pid && (t = any('s', x->id)) && x->adj) { v = t->s[x->k].v + x->adj; t->s[x->k].v = (u16)(v < 0 ? 0 : v > MAXVAL ? MAXVAL : v); t->s[x->k].pid = pid; lx_poke(&t->at); } *u = x->next; free(x); } else u = &x->next; if (!pid) for (i = 0; i < NTHING; i++) if (th_[i].kind) away(&th_[i]); sweep(); }
