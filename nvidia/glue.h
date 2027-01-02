/* What glue.c and card.c share */
#include <stddef.h>
void *memset(void *d, int c, size_t n), *memcpy(void *d, const void *s, size_t n); int memcmp(const void *a, const void *b, size_t n), strcmp(const char *a, const char *b);
#include "../src/kernel/nvapi.h"
extern const Api *A; void say(const char *f, ...), *get(unsigned long long n), put(void *p); extern struct Stack { unsigned size; void *top; unsigned char room[12288 - 16] __attribute__((aligned(16))); } stack;      /* nvidia_stack_t of nv.h */
/* The driver runs on one core, so its interrupts, its later work and its clocks take their turn on that core too, at places where that is harmless (card.c). who: which of them runs just now. To the driver each is a thread of its own */
enum { MAIN, ISR, HALF, WORK }; extern int who, spins; void pause_here(void), work_here(void); int look(const Card *c, Seen *s);
/* card.c for show.c: where the card is; is it only pretended, and is this to go wrong; and a look at the page where the card's processor writes its temperature by itself, for long pieces of work in between */
extern int asker; int user_bytes(int put, void *own, unsigned long long at, unsigned long long n);      /* asker: the process whose question is being answered, 0: sildenOS itself */
void card_place(unsigned char *bus, unsigned char *slot, unsigned char *fn), glance(void), served(const char *when, unsigned long long from); int playing(const char *s);
int show_begin(Show *h, unsigned gpu, int play); void show_tick(void), show_end(void);
