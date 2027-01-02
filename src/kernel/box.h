/* Programs made for Linux, each in a space of its own. box.c: the processor's part and memory; lx.c: what Linux would do for them. Everything here runs on one
 * helper thread; "main" is said where the main core has to do it. */
#ifndef BOX_H
#define BOX_H
#include "kernel.h"
#include "sqfs.h"
typedef struct { u64 rax, rbx, rcx, rdx, rsi, rdi, rbp, r8, r9, r10, r11, r12, r13, r14, r15, why, err, rip, cs, rflags, rsp, ss; } Cx;      /* why: the number of an exception or interrupt, 128: a call as 32-bit programs make them (int 0x80), 256: a call. cs: 0x33, or 0x23 while it runs 32-bit code; the numbers of the segments are those of Linux, because programs know them by heart */
/* something that can be opened and has contents: a file of the image, one of /home, or one in memory */
typedef struct Node { struct Node *next, *hn; int refs, kind, dirty, gone; char *path; SqNode sq; u64 *pg, npg, size, no; i64 mtime; u32 mode; int seals, mapped; u64 kept; u8 *db; u64 ndb, nd; char *low; } Node;      /* hn: the next one with the same place in the table of names (lxfs.c). pg: its contents in pages of 4 KB, each brought in when somebody wants it. db: a bit for each that was changed, nd: how many; mapped: a program writes to it directly, so nobody knows which. low: what it is read from, on another drive, and not from path */
enum { N_IMG = 1, N_HOME, N_MEM, N_DEV };      /* N_DEV: memory of a device or its driver (lxnv.c). All its pages are in the tables from the beginning; they are not counted, not swapped out, and not copied by fork */
typedef struct { u64 s, e, off; int prot, flags; Node *node; } Vma;          /* flags: 1 shared, 2 grows down (a stack) */
typedef struct Mm { int refs; u64 *top; Vma *v; int nv, cap; u64 brk0, brk, pages, next; struct Mm *nx; } Mm;
struct Box; typedef struct Box Box;
/* segments, for programs that want some of their own: Wine runs 32-bit Windows programs with them. tls: three entries of the table of segments (12 to 14, as in Linux), each thread has its own. on: this
 * thread has one. Then what it has loaded is kept too; otherwise nobody looks */
typedef struct { u16 ds, es, fs, gs; u64 tls[3]; int on; } Seg;
/* box.c */
int box_able(char *why, int n); int box_on(void); void box_off(void);        /* this helper thread becomes one that programs can run on */
void box_go(Cx *c, void *fpu, u64 *fsbase, u64 *gsbase, Seg *g, Mm *m, int us);        /* runs it until something happens (c->why), at most so many microseconds */
void mm_quiet(Mm *m); void pg_trim(void); void box_nap(int us); int box_wc(void); void box_fpu(void *fpu);
u64 pg_new(int zero); void pg_free(u64 p); void pg_ref(u64 p); u32 pg_refs(u64 p); void pg_drop(void); u64 pg_used(void); u64 box_addr(void);
u32 pg_left(void); int pg_more(void); u32 pg_slot(u64 p); void pg_slot_set(u64 p, u32 slot); int pg_slots_clear(void); u64 pg_spare(void); void mm_out(Mm *m); int mm_after(Mm *m, u64 a); extern Mm *mm_first;      /* for pager.c. pg_left: free pages, without asking the firmware; pg_slot: 1 more than the slot whose state a page still has, 0: none; mm_first, nx: all programs' memories */
/* pager.c: a page that is in the swap space leaves its slot in the page tables, not present, and not 0 */
/* in the page tables: this page belongs to a device or its driver, and it is not memory at all: sildenOS itself does not touch it */
#define P_DEV 0x400ULL
#define P_IO 0x800ULL
#define SWAPPED(s) (((u64)(s) + 1) << 12)
#define IS_SWAPPED(x) ((x) && !((x) & 1))
#define SLOT_OF(x) ((u32)((x) >> 12) - 1)
void pager_need(void), pager_gone(Mm *m), pager_drop(u32 slot), pager_share(u32 slot); int pager_in(Mm *m, Vma *v, u64 a, u64 *t); extern int pager_wait; extern u64 pager_key;
Mm *mm_new(void); void mm_free(Mm *m); Mm *mm_copy(Mm *m); u64 *mm_pte(Mm *m, u64 a, int make);
int mm_fault(Mm *m, u64 a, int write, int exec); int mm_unmap(Mm *m, u64 a, u64 e); u64 mm_map(Mm *m, u64 a, u64 n, int prot, int flags, Node *f, u64 off); int mm_protect(Mm *m, u64 a, u64 e, int prot); Vma *mm_at(Mm *m, u64 a); u64 mm_room(Mm *m, u64 n), mm_low(Mm *m, u64 n);
int ucopy(Mm *m, void *own, u64 a, u64 n, int out); int uget(Mm *m, void *own, u64 a, u64 n), uput(Mm *m, u64 a, const void *own, u64 n); int ustr(Mm *m, char *own, u64 a, int cap);
/* lxfs.c: the files that programs see. / is the image, /home is that of sildenOS, /tmp and some others are in memory */
typedef struct { u8 *b; int cap, r, n, readers, writers, named; u32 moved, at, came; } Pipe;             /* a ring. named: it has a name in a folder (mkfifo) and stays when nobody has it open; came: how many writers there have been */
typedef struct { char name[256]; u64 no; int type; } Ent;
typedef struct File { int refs, kind, flags, sub; u64 pos; Node *node; Pipe *p, *q; char *path, *text; int ntext; Ent *ent; int nent; void *x; u64 a, b_; u32 at, no; } File;      /* at (also of a pipe): lx_poke. no: what stat and /proc/N/fd call a pipe or socket by */
enum { F_NODE = 1, F_DIR, F_TTY, F_PIPE, F_NULL, F_ZERO, F_RANDOM, F_FULL, F_TEXT, F_EVENT, F_EPOLL, F_TIMER, F_SOCK, F_SOUND, F_MIC, F_WATCH, F_PROCESS, F_SIGNAL, F_ASK, F_GPU, F_SHARE };
enum { L_NONE, L_IMG, L_HOME, L_MEM, L_DEV, L_PROC };
typedef struct { int where, type, up; char path[1024]; SqNode sq; Node *node; u64 size, no; i64 mtime; u32 mode; } Loc;      /* type as in SqNode, 0: not there. up: the folder it would be in is there */
enum { LX_MOUNTS = 12 }; void lx_mounts(const char *at, const char *from), games_drives(void);      /* Steam's games on other drives (gamelib.c) */
int lxfs_start(char *why, int n); void lxfs_end(void); int lx_find(Loc *l, const char *path, int follow); i64 lx_open(const char *path, int flags, int mode, File **o); void lx_close(File *f); File *file_new(int kind); int lx_list(File *f);
i64 lx_hard(const char *a, const char *b), lx_mkdir(const char *p), lx_unlink(const char *p, int dir), lx_rename(const char *a, const char *b, int no), lx_symlink(const char *to, const char *p), lx_sync(Node *n), lx_size(Node *n, u64 size); Node *mem_node(void); void node_touch(Node *n, u64 at, u64 len); i64 lx_sock(const char *p, u64 *no), lx_fifo(const char *p, int mode); int lx_link(const Loc *l, char *o, int cap); void lx_mode(const char *p, int mode);
u64 node_page(Node *n, u64 i, int make); i64 node_read(Node *n, u64 at, void *b, u64 len), node_write(Node *n, u64 at, const void *b, u64 len); void node_put(Node *n); u64 lx_free(u64 *all); void lx_random(void *b, u64 n); extern i64 lx_wall0; u64 lx_ns(void); extern int lx_ntalk;
/* lx.c */
int nvf_may(void), nvf_proc(const char *p), nvf_list(const char *p, Ent *o), nvf_text(const char *p, char *b, int cap); File *nvf_open(int minor); void nvf_close(File *f), nvf_tidy(void); i64 nvf_ioctl(File *f, u32 q, u64 a); Node *nvf_map(File *f, u64 n, int prot, u64 off, i64 *r); int nvf_fill(Mm *m, u64 a, Node *n, int prot), nvf_ready(File *f), nvf_news(void); void nvf_seen(File *f), nvf_unmap(Node *n), nvf_revoke(void);      /* lxnv.c: NVIDIA's driver */
char *procfs_text(const char *path, int *n); int procfs_link(const char *path, char *o, int cap), procfs_type(const char *path), procfs_list(const char *path, Ent **e);
#define UTOP 0x00007FFFFFFFF000ULL
#endif
