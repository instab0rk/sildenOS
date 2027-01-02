/* A real PCI device for the Linux of vm.c (pass.c) */
#ifndef PASS_H
#define PASS_H
#include "kernel.h"
#define PASS_LOW 0xC0000000ULL                                   /* where its windows are for Linux: above the memory below 4 GB, and far above all memory */
#define PASS_HIGH (1ULL << 38)
extern int pass_on;                                              /* 0: nothing of all this is there; 1: a virtual machine has the card; 2: sildenOS's own driver (nv.c), then the machine's code leaves it alone */
int pass_wanted(int steam), pass_vendor(int v), pass_ready(u64 mb, char *why, int n), pass_begin(char *why, int n); void pass_end(void), pass_quiet(void), pass_poll(void), pass_irqs(void);
int pass_dma(u64 guest, u64 host); u64 pass_vector(int v); u32 pass_refused(void);
void pass_port(int p, int write, int size, u32 *x); int pass_at(u64 a, u64 *host, int *large); void pass_mmio(u64 a, int write, int size, u64 *v);
/* for a driver inside sildenOS (nv.c); pass_quiet() cuts it off, from any core */
void pass_sum(const void *p, u64 n, char *o);                    /* the first 8 bytes of SHA-256, as text */
int pass_own(char *why, int n), pass_own_check(void), pass_own_dma(u64 at, u64 n, int on), pass_own_shy(void), pass_own_cfg(int write, int bdf, int o, int n, u32 *v); void pass_own_card(int *bdf, u32 *id, u32 *sub, u64 *at, u64 *size), pass_own_end(int good);
u32 pass_chip(void); int gpu_dirty(void);                                             /* gpu.c: a real card, and its driver has not let go of it */
int gpu_may(void), gpu_limit(void), gpu_busy(void), gpu_on(void); void gpu_used(int on), gpu_lost(const char *why);
int nv_try(int c, char **v), nv_card(void), nv_there(void), nv_keep(void);      /* nv.c */
/* vm.c, for it */
void vm_msi(u64 a, u32 d); u32 vm_phys(int dest, int logical); void vm_unmap(u64 a, u64 n);
#endif
