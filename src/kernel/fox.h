/* Between the windows of the programs (lxsock.c, on the helpers) and Firefox's tab (fox.c, main core) */
#ifndef FOX_H
#define FOX_H
enum { FE_KEY = 1, FE_MOVE, FE_BUTTON, FE_WHEEL, FE_FINGER, FE_FOCUS, FE_LEAVE, FE_SIZE, FE_CLOSE, FE_CLIP }; enum { FOXEV = 1024 };
typedef struct { int what, a, b, c, d; } FoxEv; extern FoxEv fox_ev[FOXEV]; extern volatile u32 fox_ew, fox_er;
typedef struct { u32 *px; int w, h; } FoxPic; extern FoxPic *volatile fox_pic; extern int fox_w, fox_h; extern volatile int fox_y0, fox_y1, fox_lock, fox_windows, fox_every; extern volatile u32 fox_drawn;
#ifndef lx_work
extern volatile u32 works_[16];
#define lx_work works_[0]
#endif
typedef struct { char mime[40]; void *d; volatile u32 n; } FoxClip; extern FoxClip fox_in, fox_out;
#endif
