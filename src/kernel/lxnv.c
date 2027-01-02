/* NVIDIA's driver (nv.c, nvidia/) for programs made for Linux: /dev/nvidiactl and /dev/nvidia0. A program asks with ioctl, as in Linux, and NVIDIA's own code answers (rm_ioctl), on the driver's core, one after the other.
 *  - The thread that asks stays on its helper until the answer is there, as a Linux would not let it go either. Meanwhile it does not hold the lock, so all others go on, and it still counts as running: whoever
 *    ends its program waits for it (die), so its memory and its files cannot go away under the driver.
 *  - The driver's core never touches a program's memory. When it needs something from there, it says so (C_GET, C_PUT), and the thread copies, with the same checks as in every other call.
 *  - Programs are nobody special to the driver (os_is_administrator in card.c).
 *  - Only programs from a terminal see the card, and only while the driver shows sildenOS on it. Steam only when the folder /home/.games/card is there, with NVIDIA's libraries and the layer that brings their pictures to the X server (linux/steam/pictures.c): nvf_steam, looked at when Steam starts (fox.c). Firefox, Discord and what is behind them never will: pages from the internet have no business there. */
#include "kernel.h"
#include "box.h"
#include "lx.h"
#include "nvapi.h"
void lx_lock(void), lx_unlock(void); int xchg_(volatile int *p, int v); void pause_(void); void lx_back(Th *t); extern Calls nv_calls; int nv_serves(void);
enum { MOST = 16384 };                                                       /* NV_ABSOLUTE_MAX_IOCTL_SIZE */
static Call *ended; static unsigned numbers;                                  /* the ends of files that the driver has still to hear of, or has heard */
static void lock_(void) { while (xchg_(&nv_calls.lock, 1)) pause_(); } static void open_(void) { nv_calls.lock = 0; }
static int put_(Call *c) { int ok; lock_(); if ((ok = nv_calls.on && nv_serves())) c->next = nv_calls.first, nv_calls.first = c; open_(); return ok; }
int nvf_steam; int nvf_may(void) { return nv_calls.on && nv_serves() && cur && (cur->job >= TJ || (nvf_steam && cur->job == J_STEAM)); }
/* what the driver has let go of: files that it held on to (nv_put_file_private), and ends that it has heard of */
static void unpins(void); void nvf_tidy(void) { Call **p = &ended, *c; unpins(); while (nv_calls.back_r != nv_calls.back_w) { File *f = nv_calls.back[nv_calls.back_r % BACKS]; nv_calls.back_r++; lx_close(f); } while ((c = *p)) if (c->state == C_DONE) *p = c->mine, free(c); else p = (Call **)&c->mine; }
File *nvf_open(int minor) { File *f = file_new(F_GPU); if (!f) return 0; f->sub = minor; f->a = (u64)nv_calls.time << 32 | ++numbers; return f; }      /* the driver hears of it with the first question */
void nvf_close(File *f) { Call *c; if (!f->b_ || (unsigned)(f->a >> 32) != nv_calls.time || !(c = calloc(1, sizeof *c))) return; c->op = C_CLOSE; c->minor = f->sub; c->file = f->a; if (!put_(c)) { free(c); return; } c->mine = ended; ended = c; }
/* Passes c on and waits until it is answered; the thread stays on its helper. -EIO and not C_DONE: the driver is gone, and c stays, because whoever still has it could write into it */
static Pin *pin_(Mm *m, u64 at, u64 n); static i64 asks(File *f, Call *c) {
    Th *t = cur; u64 t0; i64 r; f->refs++; f->b_ = 1; if (!put_(c)) { f->refs--; c->state = C_DONE; return -EIO; } t0 = now_ns();
    for (;;) { int s; lx_unlock(); while ((s = c->state) < C_GET && nv_serves()) pause_(); lx_lock(); lx_back(t);
        if (s == C_GET || s == C_PUT) c->ok = ucopy(t->m, c->own, c->at, c->n, s == C_PUT); else if (s == C_PIN) c->own = pin_(t->m, c->at, c->n), c->ok = c->own != 0; else if (s == C_FILE) { File *g = fd_of((int)c->at); c->ok = 0; if (g && g->kind == F_GPU && g->a >> 32 == f->a >> 32) g->refs++, c->ok = 1, c->at = g->a, c->n = g->sub, c->own = g, g->b_ = 1; }
        else if (s == C_DONE) break; else { klog("nvidia: the driver is gone, and a program still had a question (%x)\n", c->cmd); lx_close(f); return -EIO; }
        xchg_(&c->state, C_WORK); }
    r = c->ret; if (now_ns() - t0 > 1000000000) klog("nvidia: a program waited %d ms for the driver (%d, %x)\n", (int)((now_ns() - t0) / 1000000), c->op, c->cmd); lx_close(f); return r;
}
/* Memory of the program that the card works with itself: n pages from a on. Each is brought here, made its own (not shared with another program any more) and counted once more: so it is not moved to the swap space, and it stays when the program lets go of it or ends. Until the
 * driver gives it back (unpin), or is gone */
static Pin *pins; static u64 npins; static void unpin_(Pin *p) { Pin **q; u64 i; for (q = &pins; *q && *q != p; q = &(*q)->all); if (!*q) { klog("nvidia: pages are given back that nobody holds\n"); return; } *q = p->all; for (i = 0; i < p->n; i++) pg_free(p->p[i]); npins -= p->n; free(p); }
static void unpins(void) { Pin *p = 0, *n; if (!nv_calls.unpin) return; __asm__ volatile("xchgq %0, %1" : "+r"(p), "+m"(nv_calls.unpin)); for (; p; p = n) n = p->next, unpin_(p); }
static Pin *pin_(Mm *m, u64 at, u64 n) {
    int w = at & 1; Pin *p; u64 i, *t, a = at & ~4095ULL; if (!n || n > 1 << 24 || a + n * 4096 < a || a + n * 4096 > UTOP || npins + n > sys.mem_total / 8192 || !(p = malloc(sizeof *p + n * 8))) return 0;      /* at most half of the memory */
    for (i = 0; i < n; i++, a += 4096) { t = mm_pte(m, a, 0); if (!t || (*t & 5) != 5 || (w && !(*t & 2))) { if (!mm_fault(m, a, w, 0)) break; t = mm_pte(m, a, 0); } if (!t || (*t & 5) != 5 || *t & P_DEV || (w && !(*t & 2))) break; p->p[i] = *t & 0x000FFFFFFFFFF000ULL; if (w) *t |= 0x60; pg_ref(p->p[i]); }
    if (i < n) { while (i--) pg_free(p->p[i]); free(p); return 0; } p->n = n; p->next = 0; p->all = pins; pins = p; npins += n; return p;
}
/* before the memory of all programs goes: what the driver still has of it. 1: nothing any more */
int nvf_last(void) { u64 t = now_ns(); while (pins && nv_serves() && now_ns() - t < 5000000000ULL) unpins(), pause_(); if (pins && !nv_serves()) while (pins) unpin_(pins); nv_calls.unpin = 0; if (pins) klog("nvidia: the card still has %d pages of programs, so they are left alone\n", (int)npins); return !pins; }
i64 nvf_ioctl(File *f, u32 q, u64 a) {
    Th *t = cur; Call *c; u32 nr = q & 255, size = q >> 16 & 0x3FFF; i64 r; nvf_tidy(); if ((q >> 8 & 255) != 'F') return -ENOTTY; if (!nvf_may() || (unsigned)(f->a >> 32) != nv_calls.time) return -EIO;
    if (nr == 211) { struct { u32 cmd, size; u64 at; } x; if (size != sizeof x) return -EINVAL; if (!GET(x, a)) return -EFAULT; nr = x.cmd; size = x.size; a = x.at; if (size > MOST) return -EINVAL; }      /* NV_ESC_IOCTL_XFER_CMD: for what is larger than such a number can say */
    if (!(c = calloc(1, sizeof *c + MOST))) return -ENOMEM; c->data = c + 1; if (size && !uget(cur->m, c->data, a, size)) { free(c); return -EFAULT; } c->op = C_IOCTL; c->cmd = nr; c->size = size; c->minor = f->sub; c->file = f->a; c->pid = t->pid;
    if ((r = asks(f, c)) == -EIO && c->state != C_DONE) return r; if (size && r != -EFAULT && !uput(t->m, a, c->data, size)) r = -EFAULT; free(c); nvf_tidy(); return r;
}
/* ---- mmap: the card's memory, its doorbell, and memory that the driver and the program share ---- */
static int nmaps, told_io;
/* n bytes of what the file has. Meanwhile others went on: who calls this looks at the program's memory only afterwards */
Node *nvf_map(File *f, u64 n, int prot, u64 off, i64 *r) {
    Call *c; Maps *s; Node *d; u64 sum = 0; int i; *r = -ENOMEM; nvf_tidy(); if (off) { *r = -EINVAL; return 0; } if (!nvf_may() || (unsigned)(f->a >> 32) != nv_calls.time) { *r = -EIO; return 0; } if (!(c = calloc(1, sizeof *c + MOST))) return 0; s = c->data = c + 1; c->op = C_MMAP; c->size = MOST; c->n = n; c->minor = f->sub; c->file = f->a; c->pid = cur->pid;
    if ((*r = asks(f, c))) { if (c->state == C_DONE) free(c); return 0; } for (i = 0; i < s->n; i++) { if ((s->r[i].at | s->r[i].n) & 4095 || s->r[i].at >> 47) sum = ~0ull >> 1; sum += s->r[i].n; } if (!(d = sum == n ? calloc(1, sizeof *d) : 0)) { *r = sum == n ? -ENOMEM : -EINVAL; klog("nvidia: a program wants to reach %llx bytes, and there are %llx\n", n, sum); free(c); return 0; }
    d->refs = 1; d->kind = N_DEV; d->size = n; d->no = f->a >> 32; d->mode = 0666; d->path = strdup(f->sub ? "/dev/nvidiactl" : "/dev/nvidia0"); d->db = (u8 *)c; nmaps++; return d;      /* the call stays with it: where it lies, and the token */
}
int nvf_fill(Mm *m, u64 a, Node *n, int prot) {
    Maps *s = ((Call *)n->db)->data; int i; u64 k, *t, bits = 5 | P_DEV | (prot & 4 ? 0 : 1ull << 63) | (s->ro ? 0x200 : prot & 2 ? 2 : 0) | (!s->io ? 0 : P_IO | (s->wc && box_wc() ? 0x88 : 0x18));      /* 0x200: can never be written, as box.c has it. 0x88: kind 5, 0x18: kind 3, never kept */
    if (s->io && s->wc && !box_wc() && !told_io) told_io = 1, klog("nvidia: writes of programs to the card are not collected on this core: slower\n"); mm_quiet(m); for (i = 0; i < s->n; i++) for (k = 0; k < s->r[i].n; k += 4096, a += 4096) { if (!(t = mm_pte(m, a, 1))) return 0; *t = (s->r[i].at + k) | bits; } return 1;
}
/* no program has it any more */
void nvf_unmap(Node *n) { Call *c = (Call *)n->db; Maps *s = c->data; void *token = s->token; nmaps--; if (token && (unsigned)n->no == nv_calls.time) { memset(c, 0, sizeof *c); c->op = C_UNMAP; c->own = token; if (put_(c)) c->mine = ended, ended = c; else free(c); } else free(c); free(n->path); free(n); }
/* the driver has ended, and the card is somebody else's: what programs still have of it goes away. Who touches it then ends as with any address that is not there */
void nvf_revoke(void) { Mm *m; int i, k = 0; if (nv_serves()) unpins(); else if (pins) { nv_calls.unpin = 0; while (pins) unpin_(pins); } if (!nmaps || nv_serves()) return; for (m = mm_first; m; m = m->nx) for (i = 0; i < m->nv; i++) if (m->v[i].node && m->v[i].node->kind == N_DEV && m->v[i].node->db) { mm_unmap(m, m->v[i].s, m->v[i].e); i = -1; k++; } if (k) klog("nvidia: the driver is gone, and %d places of programs that reached the card are closed\n", k); }
/* ---- something happened that a program waits for (nv_post_event) ---- */
static unsigned seen_; int nvf_news(void) { unsigned e = nv_calls.events; if (e == seen_) return 0; seen_ = e; return 1; }
int nvf_ready(File *f) { if (!nv_serves() || (unsigned)(f->a >> 32) != nv_calls.time) return 8 | 16; return nv_calls.waits[f->a & 4095] ? 3 : 0; }      /* POLLIN and POLLPRI */
void nvf_seen(File *f) { __asm__ volatile("lock; andb $0xFE, %0" : "+m"(nv_calls.waits[f->a & 4095])); }
/* what programs read about it */
static const char *const nfiles[] = { "", "/params", "/version", "/gpus", 0 };
int nvf_proc(const char *p) { int i; static const char P[] = "/proc/driver"; if (strncmp(p, P, sizeof P - 1) || !nvf_may()) return 0; p += sizeof P - 1; if (!*p) return 1; if (strncmp(p, "/nvidia", 7)) return 0; p += 7; for (i = 0; nfiles[i]; i++) if (!strcmp(p, nfiles[i])) return i == 1 || i == 2 ? 2 : 1; return 0; }
int nvf_list(const char *p, Ent *o) { int n = 0, i; if (!nvf_proc(p)) return 0; if (!strcmp(p, "/proc/driver")) { strcpy(o[0].name, "nvidia"); o[0].type = 1; return 1; } if (!strcmp(p, "/proc/driver/nvidia")) for (i = 1; nfiles[i]; i++) strcpy(o[n].name, nfiles[i] + 1), o[n++].type = i == 3 ? 1 : 2; return n; }
/* ModifyDeviceFiles 0: NVIDIA's libraries need not make the files in /dev themselves */
int nvf_text(const char *p, char *b, int cap) { if (strstr(p, "params")) return snprintf(b, cap, "ModifyDeviceFiles: 0\nDeviceFileUID: 0\nDeviceFileGID: 0\nDeviceFileMode: 438\n"); return snprintf(b, cap, "NVRM version: NVIDIA UNIX Open Kernel Module for x86_64  %s  Release Build\nGCC version:  sildenOS\n", NV_VERSION); }
