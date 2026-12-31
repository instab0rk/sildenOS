/* A real PCI device for the Linux of vm.c (pass.c) */
#ifndef PASS_H
#define PASS_H
#include "kernel.h"
#define PASS_LOW 0xC0000000ULL                                   /* where its windows are for Linux: above the memory below 4 GB, and far above all memory */
#define PASS_HIGH (1ULL << 38)
extern int pass_on;                                              /* 0: nothing of all this is there */
int pass_wanted(int steam), pass_vendor(int v), pass_ready(u64 mb, char *why, int n), pass_begin(char *why, int n); void pass_end(void), pass_quiet(void), pass_poll(void), pass_irqs(void);
int pass_dma(u64 guest, u64 host); u64 pass_vector(int v); u32 pass_refused(void);
void pass_port(int p, int write, int size, u32 *x); int pass_at(u64 a, u64 *host, int *large); void pass_mmio(u64 a, int write, int size, u64 *v);
int gpu_dirty(void);                                             /* gpu.c: a real card, and its driver has not let go of it */
/* vm.c, for it */
void vm_msi(u64 a, u32 d); u32 vm_phys(int dest, int logical); void vm_unmap(u64 a, u64 n);
#endif
