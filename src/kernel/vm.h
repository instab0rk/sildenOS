/* Shared by vm.c (processors and memory of the pretended PC) and vmdev.c (its devices). */
#ifndef VM_H
#define VM_H
#include "kernel.h"
u8 *vm_mem(u64 a);                                               /* Linux's address -> ours; 0 when it has no memory there. Gives it some if it was not used yet */
void vm_memory_back(u64 a, u64 n);                               /* main core: Linux does not need this part now */
void vm_line(int irq, int on);                                   /* a device's signal line */
extern volatile u32 works_[16];
#define vm_work works_[1]                                     /* counts what the main core has been asked for */
/* vmdev.c */
#define VM_MMIO 0xD0000000ULL
void vmdev_start(char *cmdline, int n, const char *root, const char *data, int w, int h);
void vmdev_stop(void); void vmdev_poll(void);
void vmdev_mmio(u64 a, int write, int size, u32 *val);           /* any core */
int vmdev_busy(void); void vmdev_sound(void);                      /* any core, often: the sound goes on without the main core */
int vmdev_sounds(void);                                          /* something plays */
void vm_input(int dev, int type, int code, int value);           /* dev 0 the keyboard, 1 the pointer; type 0 ends a report */
int vm_net_in(const u8 *ip, const u8 *p, int len);               /* a packet from the network: 1 when it was for Linux */
int nat_send(u32 dst, int proto, u8 *f, int len);                /* net.c */
#endif
