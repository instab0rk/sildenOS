/* =====================================================================================
 *  silden.h  -  the sildenOS programming interface.
 *
 *  Everything here works in live code: files in /src/live are compiled inside the
 *  running system and take effect the moment you save them.
 *
 *    - a file with  int main(int argc, char **argv)   becomes a command (named after the file)
 *    - a file with  void init(void)                   is a module: it can add commands and
 *      tabs, or replace parts of the interface through the hooks in os()
 *
 *  Ctrl+C stops a running program. A crash drops you back in the terminal.
 * ===================================================================================== */
#ifndef SILDEN_H
#define SILDEN_H
#include "libc.h"

/* theme colours: always use these names, never RGB, so themes can switch live */
enum { C_BACK, C_NODE, C_TEXT, C_SUB, C_LINE, C_INET, C_GW, C_PC, C_OK, C_UNK, C_BAD, C_HI, C_INPUT, C_COUNT,
       C_KEYW = C_COUNT, C_TYPE, C_FUNC, C_STR, C_NUM, C_NOTE, C_OPS, C_ALL };      /* for code; made from the thirteen colours of the theme (screen.c) */
/* the same colours inside printf strings: printf(T_OK "done" T_TEXT "\n"); */
#define T_BACK  "\1a"
#define T_NODE  "\1b"
#define T_TEXT  "\1c"
#define T_SUB   "\1d"
#define T_LINE  "\1e"
#define T_INET  "\1f"
#define T_GW    "\1g"
#define T_PC    "\1h"
#define T_OK    "\1i"
#define T_UNK   "\1j"
#define T_BAD   "\1k"
#define T_HI    "\1l"

typedef struct { int x, y, w, h; } Rect;                    /* in character cells */
enum { K_NONE, K_UP, K_DOWN, K_RIGHT, K_LEFT, K_HOME, K_END, K_INS, K_DEL, K_PGUP, K_PGDN, K_F1, K_F2, K_F3, K_F4, K_F5, K_F6, K_F7, K_F8, K_F9, K_F10, K_F11, K_F12, K_ESC,
       K_CLICK, K_RCLICK, K_WHEELUP, K_WHEELDOWN, K_DCLICK, K_ZOOMIN, K_ZOOMOUT,
       K_DRAG, K_DROP, K_HOLD, K_COPY, K_PASTE, K_SEARCH,
       K_POWER, K_BARNET, K_BARLOAD, K_BARHEAT, K_BARBAT, K_BARCLOCK, K_BARQUICK, K_BARBT, K_APPWEB, K_APPSTEAM, K_APPDISCORD, K_BARSHARE, K_BAR,
       K_PRINT, K_TOAST, K_VOLUP, K_VOLDOWN, K_MUTE, K_TILE, K_SPACE1, K_SPACE9 = K_SPACE1 + 8 };    /* K_TILE: Start and a mouse button; K_SPACE1...: the numbers of the workspaces in the top bar */    /* the parts of the top bar (windows.c) */    /* from the mouse or touchpad: the pointer's cell is in os()->mx, my.
                                                                    A double click gives K_CLICK, then K_DCLICK. os()->lines: how many
                                                                    lines a K_WHEEL... stands for. K_ZOOM...: a pinch, changes the text size.
                                                                    K_DRAG: moved with the button down, from os()->sx, sy; K_DROP: let go. K_HOLD: a finger resting on the
                                                                    touch screen. The system selects text with these; K_PASTE goes to the tab: insert clipboard() */
typedef struct { int ch; int key; int ctrl, alt, shift, logo; } Key;   /* logo = the Windows (Start) key is held */   /* ch = character, or 0 and key = K_... ; Enter = '\n', Backspace = 8, Tab = 9 */

typedef void (*DrawFn)(Rect view);
typedef int (*KeyFn)(Key k);                                 /* return 1 if the key was used */
typedef int (*CmdFn)(int argc, char **argv);
typedef struct { char name[16]; DrawFn draw; KeyFn key; void *owner; void *ctx; int panel; } Tab;   /* panel: it draws the part at the right itself, this many columns, where LIVE_STATS is otherwise */

typedef struct Sys {
    int cols, rows;              /* screen size in characters */
    int xres, yres;              /* screen size in pixels */
    int fw, fh;                  /* font cell size in pixels */
    Rect view;                   /* area the active tab may draw in; set by the chrome hook */
    Tab tabs[28]; int ntabs, tab;
    char theme[16];
    char keymap[8];
    char snapshot[32];           /* the snapshot this system was booted from */
    char cwd[256];
    char status[160];            /* message on the bottom line */
    int  status_col;
    int  dirty;                  /* /src has changes that are not in a snapshot yet */
    int  readonly;               /* booted from a CD/ISO: nothing can be saved */
    int  safemode;
    int  confirmed;              /* this snapshot has been marked as good */
    char cpu[64], firmware[64], volume[32];
    u64  mem_total, disk_total, disk_free;
    int  nmodules;
    int  cpus;                   /* processor threads in the machine */
    void (*chrome)(void);        /* draws the frame around the tabs and sets view */
    void (*tick)(void);          /* called about twice a second */
    int  mx, my;                 /* the mouse pointer's character cell */
    int  mouse;                  /* 1 while the pointer is shown */
    int  installer;              /* started from a USB stick or disc: only what installing needs runs */
    int  busy;                   /* processor threads that did something in the last half second */
    int  lines;                  /* with K_WHEELUP and K_WHEELDOWN: how many lines to scroll */
    int  sx, sy;                 /* with K_DRAG: the cell where the button went down */
    int  touch;                  /* 1: the last click, scroll or drag came from the touch screen */
} Sys;
enum { DESK2 = 27 };            /* in tab: an empty desk on a second screen */
Sys *os(void);

/* drawing: into an off-screen grid, shown by flush() */
void put(int x, int y, int ch, int fg, int bg);
int  text(int x, int y, int fg, int bg, const char *fmt, ...);  /* returns x after the text */
void fill(Rect r, int ch, int fg, int bg);
void box(Rect r, int fg, int bg, const char *title);
void flush(void);
void redraw(void);                                           /* draw everything again */
void blit(int px, int py, int w, int h, u32 *rgb);           /* raw pixels, 0xRRGGBB */
Rect rect(int x, int y, int w, int h);
void hotspot(Rect r, int key);                               /* a click inside r gives getkey() this key (K_F1..., or -'x' for a character) instead of K_CLICK; until the next redraw() */
void scroll_begin(Rect r, int top, int lo, int hi);          /* what follows is a part that scrolls smoothly: line number top is its first; it can go from lo to hi. Draw one line more above and below r */
void scroll_end(void);
int  cursor_shown(void);                                     /* for text cursors: solid while keys are being pressed, blinking otherwise */

/* input and time */
Key  getkey(int timeout_ms);                                 /* -1 waits forever; ch and key are 0 on timeout */
char *read_line(const char *prompt);                         /* lets a line be typed in the terminal; it is there until the next call */
int  interrupted(void);                                      /* 1 after Ctrl+C */
void sleep_ms(int ms); void drowse(int us);
u64  ticks_ms(void); u64 ticks_us(void);                                         /* since boot */
typedef struct { int year, month, day, hour, min, sec; } Clock;
Clock now(void);

/* files; paths use '/', relative to the current directory */
char *read_file(const char *path, size_t *len);              /* malloc'ed and 0-terminated, or 0 */
int   write_file(const char *path, const void *data, size_t len);
int   remove_path(const char *path);                         /* also whole directories */
int   make_dir(const char *path);
int   copy_path(const char *from, const char *to);              /* files or whole directories */
int   exists(const char *path);                              /* 0 no, 1 file, 2 directory */
typedef struct { char name[400]; u64 size; int dir; Clock mod; } Entry;
int   list_dir(const char *path, Entry **out);               /* count or -1; free(*out) */

/* network: waits for a connection by itself; Ctrl+C interrupts */
typedef struct { int status; char url[1024], type[64], error[160]; char *data; size_t len; } Http;
int  http_fetch(const char *url, const char *post, Http *r); /* http and https; post = form data or 0. 1 = got an answer */
void http_free(Http *r);
void url_join(const char *base, const char *link, char *out, int n);
int  net_up(int wait_ms);                                    /* 1 when online */
int fw_status(char *out, int n);                             /* the firewall in a few words; 0 when it is off */
void net_status(char *out, int n);                           /* address, "connecting" or "no adapter" */
const char *net_error(void);
u32  dns_lookup(const char *host);                           /* 0 if not found */
typedef struct Tcp Tcp;
Tcp *tcp_open(const char *host, int port); Tcp *tcp_open_home(const char *host, int port);
int  tcp_send(Tcp *t, const void *data, int len);
int  tcp_recv(Tcp *t, void *data, int max, int wait_ms);     /* 0 = closed by the other side, -1 = error or timeout */
void tcp_close(Tcp *t);

/* more than one processor thread at once. Helpers may compute, malloc, free and printf; for everything else in this
 * file (screen, files, network, time of day) they must use on_main(). Ctrl+C and crashes stop the helpers too. */
int  cores(void);                                            /* threads that can work at once, the caller included */
void parallel(void (*fn)(void *arg, int i), void *arg, int n);  /* fn(arg, 0) ... fn(arg, n - 1), spread over all threads; returns when all are done */
int  spawn(int (*fn)(void *arg), void *arg);                 /* runs fn(arg) on another thread; returns an id at once */
int  task_done(int id);                                           /* 1 when it has finished */
int  task_join(int id);                                           /* waits for it; what fn returned, or -1000 if it crashed */
void task_stop(int id);                                           /* ends it now */
int  on_main(int (*fn)(void *arg), void *arg);               /* from a helper: runs fn(arg) on the main core and waits for it */

/* copy and paste */
const char *clipboard(void);                                 /* "" when empty */
void set_clipboard(const char *text);
const u8 *clip_image(int *n); void set_clip_image(u8 *png, int n); int is_png(const u8 *d, int n);      /* a picture on it, as a PNG file; 0 when there is none. Setting one keeps the memory, which has to be from malloc */

/* system */
int  open_in_editor(const char *path);
void open_path(const char *path);                            /* opens a file with what fits it */
void audio_beep(int hz, int ms);                             /* a tone */
void add_command(const char *name, const char *help, CmdFn fn);
void go_tab(const char *name);
void add_tab(const char *name, DrawFn draw, KeyFn key);
int  run_command(const char *line);
int  set_theme(const char *name);
int  theme_count(void);
const char *theme_name(int i);
u32  theme_rgb(int color);
int  set_resolution(int w, int h);
void set_status(int color, const char *fmt, ...);
void notify(int color, const char *cmd, const char *title, const char *fmt, ...);   /* a message in the corner for some seconds; a click does cmd: a command, open:<file>, or "" */
u64  mem_used(void);
int  cpu_usage(void);                                        /* percent, over about the last second */
int  cpu_history(u8 *out, int n);                            /* the last n samples (half a second each), oldest first */
int  temperature(int *fan);                                  /* processor, degrees C, or -1; *fan: turns per minute, -1 if not known */
int  battery(int *flags, int *minutes);                      /* percent, or -1 without a battery. flags: 1 charging, 2 on mains,
                                                                4 on battery, 8 low. minutes until empty or full, -1 unknown */
#endif
