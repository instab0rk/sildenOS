/* The windows of programs made for Linux. They speak Wayland: a stream of messages over a socket, and pictures in shared memory. wl.c answers it and puts the pictures
 * together to one; what is below comes from lx.c in sildenOS, and from tests/host/wl_host.c when it is tried on another computer. */
#ifndef WL_H
#define WL_H
typedef struct Wl Wl;
/* what wl.c offers */
void wl_start(int w, int h, int mhz, const char *keymap); void wl_stop(void); void wl_resize(int view, int w, int h); void wl_rate(int mhz);
Wl *wl_new(int desk); void wl_in(Wl *c, const unsigned char *b, int n, void **f, int nf); int wl_out(Wl *c, unsigned char *b, int cap, void **f, int *nf); int wl_waits(Wl *c), wl_dead(Wl *c); void wl_gone(Wl *c);
void wl_key(int code, int on), wl_motion(int x, int y), wl_button(int code, int on), wl_wheel(int across, int v120, int smooth), wl_finger(int id, int state, int x, int y), wl_leave(void), wl_focus(int on);
void wl_move(int x, int y, int dx, int dy); int wl_held(void); int wl_holds(void);                       /* a program holds the pointer (a game that looks around with it): then only its way counts, not where it is */
int wl_tick(void); int wl_news(int *y0, int *y1); int wl_windows(void); void wl_close_top(int view); const char *wl_title(void); int wl_cursor(const unsigned **px, int *w, int *h, int *hx, int *hy);
void wl_copy(const char *mime, const void *d, unsigned n);                  /* something was copied outside */
/* There are several pictures, one for each tab that shows such programs (fox.h: DESKS), and each has its own windows, keys, pointer and clipboard. What is above and below is about
 * the one that wl_use() has chosen; wl_new() says to which one a program belongs, and what it sends goes there by itself */
enum { WL_DESKS = 4 }; typedef struct { unsigned *pic; int w, h; } WlPic; extern WlPic wl_desk[WL_DESKS]; extern int wl_on; int wl_use(int desk);
/* Every window of a program is one of sildenOS' own windows. So each has a view: a part of the desk's picture that is its own, as large as sildenOS' window. They lie one below the other, and sildenOS
 * shows each where it belongs. All of them are one picture, so the pointer, menus and dragging work across them without anybody doing something about it. View 0 is always there, also without a
 * window, and wl_first() brings another window there when its own has gone; what belongs to another window (a dialog) is in the view of that one. When all are taken the next window comes on top in view 0 */
enum { WL_VIEWS = 6 }; typedef struct { int on, y, w, h; char title[80]; int game, gw, gh; } WlView; extern WlView wl_views[WL_DESKS][WL_VIEWS]; extern unsigned wl_back; void wl_game(int view, int w, int h); /* game: it is one that Steam has started. gw, gh: it has the whole screen and shall draw in this size, which is then made as large as fits without changing its shape; 0: it is a window like others */ void wl_front(int view), wl_first(int view), wl_screen(int w, int h);      /* back: what is seen where no window is. screen: how large programs think the screen is, when it is not their own window */
#define wl_pic (wl_desk[wl_on].pic)
#define wl_w (wl_desk[wl_on].w)
#define wl_h (wl_desk[wl_on].h)
extern unsigned wl_pictures;
/* what it needs. An object is an open file: memory with pictures in it, or an end of a pipe */
int wlx_read(void *o, unsigned long long at, void *to, unsigned n); void wlx_put(void *o); int wlx_copy(void *o, unsigned long long at, unsigned stride, void *to, unsigned to_stride, unsigned n, int rows); void wlx_old(unsigned *pic);      /* a picture that is not needed any more; somebody may still be reading it */ void wlx_free(int on);      /* copy: a part of a picture. free(1): what follows is wl.c's own business, others may go on meanwhile; free(0): no longer */ void *wlx_text(const char *s, int n);
int wlx_give(void *o, const void *d, int n);                                /* into a pipe: how much went in, 0 later, -1 nobody listens */
void *wlx_pipe(void **their); int wlx_take(void *o, void *d, int n);        /* out of ours: -1 for the end, -2 later */
void wlx_copied(const char *mime, const void *d, unsigned n);               /* a program has copied something */
unsigned wlx_ms(void); void wlx_log(const char *f, ...);
#endif
