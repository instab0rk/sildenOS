/* What sildenOS gives to NVIDIA's driver (Api) and what it gets from it (Drv). glue.c and card.c are compiled by gcc, src/kernel/nv.c by TinyCC, whose functions take their arguments as on Windows: hence MS.
 * Both have to be of the same version */
#ifndef NVAPI_H
#define NVAPI_H
#ifdef __TINYC__
#define MS
#else
#define MS __attribute__((ms_abi))
#endif
enum { API_VERSION = 4 };
/* The card's own screens. Both sides see one Show: nvidia/show.c lights them, src/kernel/show.c says which and draws on them. sildenOS writes a wish (what ... oh) and then counts ask up; the driver does it between its other
 * work, writes ok and why, and lets got follow. All the rest is written by the driver alone: news is counted up before and after the list of screens changes, so it is odd while that happens, and times with each time that a screen comes.
 *  S_SET   screen which: a picture of w x h, shown in the mode way (its size is the raster's) at x, y, as large as ow x oh there; everything around it is black. at then says where its pixels are (BGRX, one row every pitch bytes)
 *  S_DARK  screen which goes dark, its picture is no more       S_RATE  how often a second it really shows a picture: rate, a second * 1000
 *  S_PLAY  only for pretended screens: which was unplugged (way 0) or plugged in (1)
 * ok: 1 done, 0 refused, -1 refused because the card cannot enlarge or shrink that picture. gone: sildenOS does not draw there any more, so everything can go dark at the end
 * view: where pretended screens are painted, small, so that somebody can see them: the firmware's picture */
enum { SCREENS = 8, WAYS = 160 }; enum { S_SET = 1, S_DARK, S_RATE, S_PLAY };
typedef struct { int w, h, mhz, khz, first; } Way;                             /* mhz: pictures a second * 1000; first: what the screen prefers */
typedef struct { int there, times, nway, size; char plug[16]; Way way[WAYS]; unsigned char ed[2048]; volatile int lit, now, pitch, w, h, rate; volatile unsigned long long at, bytes; } Screen;
typedef struct { volatile int ready, n, gone, ok; volatile unsigned news, ask, got; int what, which, way, w, h, x, y, ow, oh; char why[120]; unsigned long long view; int vw, vh, vpitch; Screen s[SCREENS]; } Show;
/* The card. window: address and size of each of its six (0: none). play: no real driver work, the way there and back is only pretended (gpu native test); then what is to go wrong. seconds 0: until somebody wants the end. show 0: no pictures */
typedef struct { int bdf; unsigned id, sub; unsigned long long window[6], size[6]; int seconds; char play[12]; Show *show; } Card;
/* What the driver's core lets the others see: everything here is written by it alone, in the order value, then time. The guard (nv.c) reads it on another core and never asks the driver for anything */
enum { N_IDLE, N_CORE, N_PROBE, N_START, N_RUN, N_END, N_DONE };
typedef struct { volatile int step, temp, watt, most, touched, clean, fatal; volatile unsigned count; volatile unsigned long long at; char name[64], why[160]; int left; } Seen;      /* watt: -1 = not known, or not written for 5 s; fatal: the driver itself says that it cannot go on; touched: the card was started; clean: its driver has ended it properly; at: ns of the last temperature; left: bytes that did not come back */
typedef struct { int version; MS void *(*mem)(unsigned long long n); MS void (*unmem)(void *p); MS void *(*pages)(unsigned long long n); MS void (*unpages)(void *p, unsigned long long n); MS unsigned long long (*ns)(void); MS void (*delay)(unsigned long long us);
    MS void (*say)(const char *line); MS void (*random)(void *p, int n); MS unsigned (*date)(void); MS int (*thread)(void); MS int (*cores)(void);
    /* for a card. cfg: settings of a PCI device, 1, 2 or 4 bytes; 0 = refused. dma: the card may (on: 1 read, 2 write, 3 both) or may no longer (0) reach n pages of 4 KB from there; 0 = that did not work. reach: can this core read and write there?
     * file: 0 the program of the card's own processor, 1 its helpers; checked already. asked: somebody wants the end, as soon as possible */
    MS int (*cfg)(int write, int bdf, int reg, int bytes, unsigned *v); MS int (*dma)(unsigned long long at, unsigned long long n, int on); MS int (*reach)(unsigned long long at, unsigned long long n); MS const void *(*file)(int which, unsigned *size); MS unsigned long long (*table)(int which); MS int (*asked)(void); } Api;
typedef struct { int version; MS int (*start)(void); MS void (*stop)(void); MS int (*lacking)(void); MS unsigned long long (*memory)(void); MS int (*look)(const Card *c, Seen *s); } Drv;      /* start: 0 = right, otherwise which step was refused. look: 0 = right, otherwise why says what was not */
#endif
