/* Fetching many things at once: http_start(), then look at state now and then, and http_drop() when done with it. */
#ifndef HTTP_H
#define HTTP_H
#include "fiber.h"
enum { H_LATER = 1, H_QUIET = 2, H_NOCOOKIE = 4, H_KEEP = 8, H_RELOAD = 16, H_ORPHAN = 32, H_HEAD = 64, H_STAY = 128, H_NEAR = 256, H_PUBLIC = 512, H_HOME = 1024 };      /* for scripts: H_HEAD keeps the answer's head, H_STAY follows no redirect, H_NEAR only one to the same site, H_PUBLIC none into the local network; H_HOME: a Wren program, which may ask devices at home at any port */
                                                                       /* H_LATER: not urgent; H_KEEP: may come from memory, and stay there; H_NOCOOKIE: from another site than the page */
typedef struct HReq { struct HReq *next; char *url, *post, *extra, *body, *head; int nbody; char method[16]; const char *accept; int flags, state, ok, fresh, got, size; Http r; Fib *fib; void *ctx; } HReq;      /* state: 0 waiting, 1 on its way, 2 finished */
HReq *http_start(const char *url, const char *post, const char *extra, const char *accept, int flags);
HReq *http_ask(const char *method, const char *url, const char *head, const char *body, int n, int flags);      /* what a script wants: every line of the head but Host, Cookie and the like is its own */
void http_drop(HReq *q); void http_go(void); int http_active(void); void http_tick(void);
void brotli_dictionary(const u8 *d); int brotli_ready(void); u8 *brotli(const u8 *in, int n, int *on, int max);
int tcp_alive(Tcp *t);
#endif
