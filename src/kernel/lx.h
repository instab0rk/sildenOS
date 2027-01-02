/* Between lx.c (threads, calls), lxsock.c (sockets, and the way to the windows and the network) and fox.c (Firefox in its tab). Whoever touches anything here holds the lock,
 * except where "main" is said: that belongs to the main core. */
#ifndef LX_H
#define LX_H
#include "box.h"
#undef ENOENT
#undef ERANGE
enum { EPERM = 1, ENOENT = 2, ESRCH = 3, EINTR = 4, EIO = 5, E2BIG = 7, ENOEXEC = 8, EBADF = 9, ECHILD = 10, EAGAIN = 11, ENOMEM = 12, EACCES = 13, EFAULT = 14, EEXIST = 17, EDEADLK = 35, ENOTDIR = 20, EINVAL = 22, EMFILE = 24, ENOTTY = 25, ESPIPE = 29, EROFS = 30, EPIPE = 32, ERANGE = 34, ENOSYS = 38, EDESTADDRREQ = 89, EMSGSIZE = 90, EOPNOTSUPP = 95, EAFNOSUPPORT = 97, EADDRINUSE = 98, ENETUNREACH = 101, ECONNRESET = 104, EISCONN = 106, ENOTCONN = 107, ETIMEDOUT = 110, ECONNREFUSED = 111, EALREADY = 114, EINPROGRESS = 115 };
#define BLOCK (-100000)
#define CORES 8                                                              /* what programs are told: they start as many threads as they find processors */
enum { NFD = 8192, NTH = 1024, NSIG_ = 65, NJOB = 17, TJ = 8 };
typedef struct { int refs, n; File *f[NFD]; u8 cloexec[NFD]; } Fds;
typedef struct { int refs; u64 h[NSIG_], flags[NSIG_], rest[NSIG_], mask[NSIG_]; } Sigs;
typedef struct { int refs; char cwd[1024]; int umask; } Fs;
typedef struct Th { int used, tid, pid, ppid, pgid, sid, state, code, killed, sys, first, exiting, vfork_of, job, on, die, diecode, inq, fast, kind; u64 run, rdy, ns0; struct Th *qn; Cx c; u64 fs, gs; Seg seg; Mm *m; Fds *fd; Sigs *sg; Fs *f; u64 pend, direct, mask, was, haswas, clear, until, key; int woken; u32 since; u64 alt, altn; int altf; char name[16]; char *exe, *args; int nargs; u64 start, ns, robust, waketime, bits, *keys; int nkey, fifo; u8 fpu[1024]; u64 pia; u32 pin; int place; } Th;      /* state: 1 can run, 2 waits, 3 has ended and somebody will ask how. pid: of the process, tid: of the thread; on: the helper it runs on; die: it shall end when it comes back from there; inq: it is in the queue, kind: among which (lx.c); direct: signals in pend that were sent to this thread, not to its process. keys: of the futexes, when it waits for several. fifo: number + 1 of a pipe with a name that is open, but has nobody at the other end yet */
int lx_apart(Th *t); Th *th_of(int tid);
extern Th *cur;                                                              /* whose call this is. Everybody who takes the lock sets it */
/* What is run: 0 for a command that others wait for, 1 Firefox, 2 what installs it, 3 and 4 the same for Discord, 5 the sound of them all, 6 and 7 Steam and what installs it, from TJ on the programs that have a terminal to themselves. The rings of its terminal are between the main core and the helpers */
enum { OUT = 1 << 16, IN = 4096 }; enum { J_FOX = 1, J_DISCORD = 3, J_SOUND = 5, J_STEAM = 6 }; enum { J_FREE, J_ASKED, J_RUNS, J_DONE };
typedef struct Job { volatile int state, sig, first, code, view, desk; u8 out[OUT], in[IN]; volatile u32 ow, or_, iw, ir; volatile int eof, want; volatile int cols, rows, winch; u32 iflag, oflag, cflag, lflag; u8 cc[32]; int fgpg; char why[200]; int claude; char *path; char **argv; int argc; const char *const *env; char cwd[512]; } Job;      /* view (lxfs.c): 1 of /home it sees only its own things and the downloads, 2 not even those, 3 all but what belongs to other programs. And 4: it is Discord, 8: it is Steam, which sees /home/.games and nothing else. desk: on which picture its windows are (fox.h) */
extern Job job[NJOB]; void lx_idle(void), lx_disk(int all); int lx_queued(void); int job_start(int j), job_over(int j);                 /* main */
int lx_line(int j, char *o, int cap);                                       /* main: the next whole line it has written */
u64 now_ns(void); void lx_poke(u32 *what);                              /* something has changed that a waiting thread may wait for. what: the "at" of the pipe, socket, ... that it is; 0: anything */
extern volatile u32 lx_ext;
#ifndef lx_work
extern volatile u32 works_[16];                                 /* one line of the cache: whoever sleeps until lx_work changes wakes up for vm_work (vm.h) as well */
#define lx_work works_[0]
#endif
 void lx_wake(void);                              /* main: the same */
File *fd_of(int fd); int fd_put(File *f, int from, int cloexec), fd_close(int fd); int path_at(int fd, u64 up, char *o, int cap, int empty); void sig_to(Th *t, int s);
#define PUT(a, x) (uput(cur->m, (a), &(x), sizeof(x)))
#define GET(x, a) (uget(cur->m, &(x), (a), sizeof(x)))
#define WAITS(f) ((f)->flags & 0x800 ? -EAGAIN : BLOCK)
/* lxsock.c */
typedef struct { u64 a, n; } Iov;
i64 sk_call(int nr, u64 a, u64 b, u64 c, u64 d, u64 e, u64 g); int sk_ready(File *f); u32 sk_stamp(File *f), sk_at(File *f); void snd_main(int up); void sk_close(File *f); i64 sk_io(File *f, u64 a, u64 n, int write); int sk_has(File *f); void sk_start(void), sk_end(void), sk_chores(u64 now, u64 *next);
/* lxwatch.c */
i64 wt_new(int fl), wt_add(File *f, const char *path, u32 mask), wt_rm(File *f, int wd), wt_read(File *f, u64 a, u64 n); int wt_has(File *f); void wt_close(File *f), wt_tell(const char *p, u32 mask, u32 cookie, int dir), wt_moved(const char *a, const char *b);
int sk_line(File *f, int udp, char *b, int cap, int k); /* lxipc.c */
i64 ipc_call(int nr, u64 a, u64 b, u64 c, u64 d, u64 e); void ipc_end(int pid); u32 ipc_at(int id);
void lxnet_pump(void); int lxnet_open(void);                                 /* main */
#endif
