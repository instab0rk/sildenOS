/* Between the windows of the programs (lxsock.c, on the helpers) and their tabs (fox.c, main core). Every tab has a desk: its own picture, keys and clipboard. 0 is Firefox's, 1 Discord's,
 * 2 Steam's, with the games. Which one a program belongs to is said in its job (lx.h) */
#ifndef FOX_H
#define FOX_H
enum { FE_KEY = 1, FE_MOVE, FE_BUTTON, FE_WHEEL, FE_FINGER, FE_FOCUS, FE_LEAVE, FE_SIZE, FE_CLOSE, FE_CLIP, FE_FRONT, FE_FIRST, FE_GAME }; enum { FOXEV = 1024, DESKS = 4, VIEWS = 6 };
typedef struct { int what, a, b, c, d; } FoxEv; typedef struct { u32 *px; int w, h; struct { int on, y, w, h; } v[VIEWS]; } FoxPic;      /* v: the windows in it (wl.h) */ typedef struct { char mime[40]; void *d; volatile u32 n; } FoxClip;
/* w, h: the size it shall have. y0, y1: which rows are new, under fox_lock. windows: how many. every: us between two pictures. title: what the window in front calls itself, and titles how
 * often that has changed, under fox_lock; names: the same for each window. sw, sh: how large the screen is, 0: as the window. held: a program holds the pointer where it is (1), or keeps it in its window (2), and 4: it wants no arrow there; it wants to know how far the hand goes. in: copied in sildenOS; out: in a program; whose turn it is, is in .n */
typedef struct { FoxEv ev[FOXEV]; volatile u32 ew, er; FoxPic *volatile pic; int w, h, sw, sh; volatile int y0, y1, windows, every; volatile u32 drawn, titles; char title[80], names[VIEWS][80]; volatile int games[VIEWS], held; FoxClip in, out; } FoxDesk;
extern FoxDesk fox_[DESKS]; extern volatile int fox_lock;
#ifndef lx_work
extern volatile u32 works_[16];
#define lx_work works_[0]
#endif
#endif
