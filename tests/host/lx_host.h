/* Between lx_host.c (sildenOS's headers) and lx_host_os.c (those of the Linux it is tried on) */
typedef unsigned long long U64;
typedef struct { U64 rax, rbx, rcx, rdx, rsi, rdi, rbp, r8, r9, r10, r11, r12, r13, r14, r15, why, err, rip, cs, rflags, rsp, ss; } HCx;      /* as Cx in box.h */
typedef struct { unsigned short ds, es, fs, gs; U64 tls[3]; int on; } HSeg;   /* as Seg in box.h */
U64 h_arena(U64 bytes);                                                      /* the memory that programs get their pages from. Its address */
void *h_pages(U64 n);
typedef struct Space Space; Space *h_space(void); void h_space_end(Space *s); void h_map(Space *s, U64 a, U64 pa, U64 n, int prot); void h_unmap(Space *s, U64 a, U64 n);
void h_run(Space *s, HCx *c, void *fpu, U64 *fs, U64 *gs, HSeg *g, U64 *addr);
void h_tick(int us); int h_thread(int (*fn)(void *), void *x); int h_done(int t), h_join(int t); int h_id(void); void h_nap(int us), h_wake(void); void h_sleep(int us);
U64 h_tsc(void), h_ns(void); long long h_wall_ms(void); void h_random(void *p, int n); void h_say(const char *s, int n), h_out(const char *s, int n);
void h_case(char *p); int h_open(const char *p, int write); void h_close(int f); long long h_io(int f, void *p, U64 n, U64 at, int write); int h_stat(int f, U64 *size, long long *mtime, int *dir), h_cut(int f, U64 size), h_mkdir(const char *p), h_remove(const char *p), h_rename(const char *a, const char *b);
int h_list(const char *p, void (*add)(void *x, const char *name, int dir, U64 size, long long mtime), void *x);
int h_tcp(unsigned ip, int port), h_tcp_on(int f), h_send(int f, const void *p, int n), h_recv(int f, void *p, int n); void h_fin(int f); int h_udp(void), h_udp_send(int f, const void *p, int n), h_udp_any(void), h_udp_to(int f, unsigned ip, int port, const void *p, int n), h_udp_from(int f, void *p, int n, unsigned *ip, int *port); int h_line(char *o, int n); void h_exit(int c); const char *h_env(const char *n);
