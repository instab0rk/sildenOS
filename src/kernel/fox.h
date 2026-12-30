/* Between the windows of the programs (lxsock.c, on the helpers) and their tabs (fox.c, main core). There are two: desk 0 is Firefox's, 1 is Discord's. Each has its own picture,
 * keys and clipboard. Which one a program belongs to follows from its job (lx.h) */
#ifndef FOX_H
#define FOX_H
enum { FE_KEY = 1, FE_MOVE, FE_BUTTON, FE_WHEEL, FE_FINGER, FE_FOCUS, FE_LEAVE, FE_SIZE, FE_CLOSE, FE_CLIP }; enum { FOXEV = 1024, DESKS = 2 };
typedef struct { int what, a, b, c, d; } FoxEv; extern FoxEv fox_ev[DESKS][FOXEV]; extern volatile u32 fox_ew[DESKS], fox_er[DESKS];
typedef struct { u32 *px; int w, h; } FoxPic; extern FoxPic *volatile fox_pic[DESKS]; extern int fox_w[DESKS], fox_h[DESKS]; extern volatile int fox_y0[DESKS], fox_y1[DESKS], fox_lock, fox_windows[DESKS], fox_every[DESKS]; extern volatile u32 fox_drawn[DESKS], lx_work;
extern char fox_title[DESKS][80]; extern volatile u32 fox_titles[DESKS];      /* what the front window calls itself, and how often that has changed. Under fox_lock */
typedef struct { char mime[40]; void *d; volatile u32 n; } FoxClip; extern FoxClip fox_in[DESKS], fox_out[DESKS];
#endif
