/* Swap space: swap.c has the room on the disk, the key and the command; pager.c moves pages of programs for Linux there and back. */
#ifndef SWAP_H
#define SWAP_H
#include "kernel.h"
enum { PIECE_SLOTS = 256 };                                                  /* a slot is a page of 4 KB, a piece 1 MB */
typedef struct { volatile int on, bad; u32 n, lim, used, vm, vmbusy, have, most; volatile int grows, stuck; u16 *refs; u32 *gen, *sum; volatile u64 out, in, vmout, vmin; } Swap;      /* n: pieces, as many as there are tables for. have: so many the disk has lent; with "swap auto" (grows) that changes, and most is what it could become. stuck: the disk gave no more, until main looks again. lim: up to there they are for programs, from there on for Steam's Linux. used: slots that programs have something in. gen: how often a slot was written, 0: never */
extern Swap sw;
void swap_seal(u32 slot, const void *page, void *to);                       /* one more state of this slot: encrypted into to, with its sum noted */
int swap_unseal(u32 slot, const void *from, void *page);                     /* 0: that is not what was written there last */
int swap_io(u32 slot, u32 n, void *p, int wr);                              /* main: n slots of one piece */
u64 swap_vm_open(void); void swap_vm_close(void); int swap_vm_rw(u64 p, u8 *b, u64 n, int write);      /* main: the disk for Steam's Linux (vmdev.c). Its size in bytes, 0: none */
const char *swap_get(void); int swap_done(void); void swap_tick(void), swap_lost(void);
/* pager.c. Whoever calls these holds the lock of lx.c, except where "main" is said */
int pager_start(void); void pager_free(void);                                /* main, with nothing in it */
int pager_back(char *why, int n);                                            /* main: brings all of it back into memory */
int swap_grow(void *x);                                                       /* main, with the lock of lx.c held by whoever asks: more room on the disk. 0: there is none */
int pager_fit(int tight); int pager_move(void); void pager_still(void);      /* main: begins to give room back; goes on with it, 0: nothing to do; stops it */
void pager_main(void); extern volatile int pager_work, pager_here;          /* main: does what waits for the disk. here: something has come, chores() wakes who waits for it */
extern u32 pager_n[8]; int pager_come(u64 key); void pager_need(void); void pager_drop(u32 slot); void pager_reset(void); const char *mem_short(int clear);
u64 mem_left(void); void mem_look(void);                                     /* cpu.c: how much memory the firmware could still give; main: looks at it closely */
#endif
