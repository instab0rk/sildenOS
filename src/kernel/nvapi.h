/* What sildenOS gives to NVIDIA's driver (Api) and what it gets from it (Drv). glue.c and card.c are compiled by gcc, src/kernel/nv.c by TinyCC, whose functions take their arguments as on Windows: hence MS.
 * Both have to be of the same version */
#ifndef NVAPI_H
#define NVAPI_H
#ifdef __TINYC__
#define MS
#else
#define MS __attribute__((ms_abi))
#endif
enum { API_VERSION = 7 };
#define NV_VERSION "620.73.04"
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
/* Questions of programs made for Linux (lxnv.c). One Call for each, in memory of sildenOS; it stands in the list first, under lock, until the driver takes it. state: the asking thread waits for anything from C_GET on. C_GET, C_PUT: n bytes from the program's
 * memory (at) to own, or from own to there; C_FILE: which file is number at of the program? Then at is what file says below, n its minor, own the thing to give back. Each time ok says whether that went well, and C_WORK that the driver goes on.
 * file: a number for each open file, never the same twice; time: counts the starts of the driver. on: somebody listens. back: files that the driver gives back. mine: for lxnv.c alone */
/* C_PIN: n pages of the program from at on (bit 0: the card also writes) are held where they are, whatever the program does; own is a Pin then, in memory of sildenOS. The driver gives it back by putting it first into unpin */
typedef struct Pin { struct Pin *next, *all; unsigned long long n, p[]; } Pin;
enum { C_ASKED, C_WORK, C_GET, C_PUT, C_FILE, C_PIN, C_DONE }; enum { C_IOCTL, C_CLOSE, C_MMAP, C_UNMAP }; enum { BACKS = 1024 };
typedef struct Call { struct Call *next, *mine; volatile int state; int op, minor, pid; unsigned cmd, size; unsigned long long file; void *data; volatile int ok; int ret; void *own; unsigned long long at, n; } Call;
typedef struct { volatile int lock, on; volatile unsigned time; Call *volatile first; void *back[BACKS]; volatile unsigned back_w, back_r; volatile unsigned events; volatile unsigned char waits[4096]; Pin *volatile unpin; } Calls;
/* C_MMAP: what the file has for a program to reach, as the driver allowed it before (NV_ESC_RM_MAP_MEMORY). Call.n bytes are wanted, and this comes into Call.data. io: the card's own memory or registers, wc: writes may be collected, ro: only to read; token: goes back with C_UNMAP (Call.own) when no program has it any more, and until
 * then that memory is given to nobody else. events counts what happened that somebody could wait for, waits[number of the file % 4096] says what: 1 something, 2 something to fetch */
typedef struct { int n, io, wc, ro; void *token; struct { unsigned long long at, n; } r[]; } Maps;
/* The card. calls: 0 or the questions of programs. window: address and size of each of its six (0: none). play: no real driver work, the way there and back is only pretended (gpu native test); then what is to go wrong. seconds 0: until somebody wants the end. show 0: no pictures */
typedef struct { int bdf; unsigned id, sub; unsigned long long window[6], size[6]; int seconds; char play[12]; Show *show; Calls *calls; } Card;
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
