/* So that logs never fill the disk. sildenOS's own have a fixed size (cpu.c). Those of programs grow: Steam, games, Firefox and others write them into their hidden folders in /home. Ten minutes after the start and then every six hours all of them
 * are counted, a little at a time, and when they are larger than the limit together (20 GB, "logs limit"), the oldest are deleted until nine tenths are left.
 *  - A log is a file whose name ends with .log, .log.1, .dmp and the like, or that lies in a folder called logs, crashes or dumps.
 *    Not 000123.log: that is how LevelDB calls its data (Steam, browsers), wherever it lies. Nor what is in .git/logs.
 *  - Only what nothing has been written to for a day is deleted, and never anything outside those hidden folders: a log in a project is yours.
 *  - What Claude Code writes down are your chats. They are counted, but never deleted; neither is anything in .config. */
#include "kernel.h"
#define CFG "/system/logs.cfg"
i64 day_no(int y, int m, int d); u64 tsc_ms(void), ticks_us(void); void notify(int col, const char *cmd, const char *title, const char *f, ...); int home_path(const char **a);
enum { MAXL = 20000, LIMIT = 20 }; typedef struct { char *p; u64 size; i64 at; int keep; } Log_;
static Log_ *l_; static int nl, step; static char **todo; static int ntodo, captodo; static u64 sum_, kept_, last_sum, last_kept, due, gone_; static int ngone, full_, seen_; static i64 born;
static i64 mins(const Clock *c) { return day_no(c->year, c->month ? c->month : 1, c->day ? c->day : 1) * 1440 + c->hour * 60 + c->min; }
static int ends(const char *n, const char *e) { int a = (int)strlen(n), b = (int)strlen(e); return a >= b && !stricmp(n + a - b, e); }
/* in: the folder is one for logs */
int log_named(const char *n, int in) { char b[300]; int i; for (i = 0; isdigit((u8)n[i]); i++); if (i && !stricmp(n + i, ".log")) return 0; if (in) return 1; snprintf(b, sizeof b, "%s", n); for (i = (int)strlen(b); i > 0 && (isdigit((u8)b[i - 1]) || b[i - 1] == '.'); i--); if (i < (int)strlen(b) && b[i] == '.') b[i] = 0; return ends(b, ".log") || ends(b, ".log.old") || ends(b, ".log.gz") || ends(b, ".dmp") || ends(b, ".mdmp"); }
int log_folder(const char *n) { return !stricmp(n, "logs") || !stricmp(n, "crashes") || !stricmp(n, "dumps") || !stricmp(n, "crash reports"); }
/* the folders with the games themselves are large and have saved games in them: only what says .log there */
static int inside_(const char *p, const char *w) { const char *q = p; int n = (int)strlen(w); for (; *q; q++) if (*q == '/' && !strnicmp(q + 1, w, n) && (q[1 + n] == '/' || !q[1 + n])) return 1; return 0; }
static u64 limit_(void) { static u64 v; if (!v) { char *t = read_file(CFG, 0); int n = t ? atoi(t) : 0; free(t); v = n > 0 && n <= 1000 ? n : LIMIT; } return v; } static int newlimit; u64 logs_limit(void) { return (newlimit ? (u64)newlimit : limit_()) << 30; }
static void push(const char *p) { if (ntodo == captodo) { char **n = realloc(todo, (captodo + 256) * sizeof *n); if (!n) return; todo = n; captodo += 256; } if ((todo[ntodo] = strdup(p))) ntodo++; }
static void clear_(void) { while (nl) free(l_[--nl].p); while (ntodo) free(todo[--ntodo]); }
static void begin(void) { Entry *e; int i, n; char b[600]; Clock c = now(); clear_(); sum_ = kept_ = 0; full_ = 0; born = mins(&c); if (!l_ && !(l_ = malloc(MAXL * sizeof *l_))) return; n = list_dir("/home", &e); for (i = 0; i < n; i++) if (e[i].dir && e[i].name[0] == '.' && stricmp(e[i].name, ".config")) snprintf(b, sizeof b, "/home/%s", e[i].name), push(b); if (n >= 0) free(e); step = 1; }
static void folder(char *p) {
    Entry *e; int i, n = list_dir(p, &e), claude = !strnicmp(p, "/home/.claude", 13), game = inside_(p, "common") || inside_(p, "compatdata"); const char *me = strrchr(p, '/'); int in = !game && !inside_(p, ".git") && (log_folder(me ? me + 1 : p) || inside_(p, "logs")); char b[1200];
    for (i = 0; i < n; i++) { if (strlen(p) + strlen(e[i].name) > 500) continue; snprintf(b, sizeof b, "%s/%s", p, e[i].name); if (e[i].dir) { push(b); continue; } if (!(claude && ends(e[i].name, ".jsonl")) && !log_named(e[i].name, in)) continue; sum_ += e[i].size; if (claude) { kept_ += e[i].size; continue; } if (nl == MAXL) { full_ = 1; continue; } if ((l_[nl].p = strdup(b))) l_[nl].size = e[i].size, l_[nl++].at = mins(&e[i].mod); }
    if (n >= 0) free(e);
}
static int older(const void *a, const void *b) { i64 x = ((const Log_ *)a)->at, y = ((const Log_ *)b)->at; return x < y ? -1 : x > y; }
/* one step; 1: there is more to do */
static int next_(void) {
    static int at; u64 most = logs_limit(); if (step == 1) { if (ntodo) { char *p = todo[--ntodo]; folder(p); free(p); return 1; } qsort(l_, nl, sizeof *l_, older); at = 0; gone_ = 0; ngone = 0; step = sum_ > most ? 2 : 3; return 1; }
    if (step == 2) { if (at < nl && sum_ > most / 10 * 9 && l_[at].at < born - 1440) { Log_ *q = &l_[at++]; if (remove_path(q->p)) sum_ -= q->size, gone_ += q->size, ngone++, q->size = 0; return 1; } step = 3; return 1; }
    if (step == 3) { last_sum = sum_; last_kept = kept_; seen_ = 1; step = 0; klog("logs: %d MB in %d files, at most %d GB%s\n", (int)(sum_ >> 20), nl, (int)(most >> 30), full_ ? ", and more files than are looked at in one go" : ""); if (ngone) klog("logs: %d old ones deleted, %d MB\n", ngone, (int)(gone_ >> 20));
        { static int told; if (sum_ > most && !told) { told = 1; notify(C_GW, "", "Logs", "%d GB, more than the limit of %d GB, and what is left is in use or yours. The command logs shows it", (int)(sum_ >> 30), (int)(most >> 30)); } } fs_stat(); }
    return 0;
}
void logs_tick(void) { u64 t = ticks_ms(), t0; extern int locked; const char *h = "/home"; if (!due) due = 600000; if (sys.safemode || sys.installer || sys.readonly || (!step && t < due)) return; if (!step) { due = t + 6 * 3600000ull; if (!home_path(&h) || now().year < 2026) return; begin(); return; } t0 = ticks_us(); while (ticks_us() - t0 < 1500 && next_()); }
int logs_known(u64 *n, u64 *most) { *n = last_sum; *most = logs_limit(); return seen_; }
static void size_(char *o, u64 n) { if (n >> 30) sprintf(o, "%d.%d GB", (int)(n >> 30), (int)((n >> 20) % 1024 * 10 / 1024)); else if (n >> 20) sprintf(o, "%d MB", (int)(n >> 20)); else sprintf(o, "%d KB", (int)((n + 1023) >> 10)); }
static int bigger(const void *a, const void *b) { u64 x = ((const Log_ *)a)->size, y = ((const Log_ *)b)->size; return x > y ? -1 : x < y; }
static int c_logs(int c, char **v) {
    char a[24], b[24]; int i; if (c == 3 && !strcmp(v[1], "limit")) { char t[20]; int n = atoi(v[2]); if (n < 1 || n > 1000) { printf("logs limit <1 to 1000>, in GB\n"); return 1; } sprintf(t, "%d\n", n); if (!write_file(CFG, t, strlen(t))) { printf("That could not be saved.\n"); return 1; } newlimit = n; }
    else if (c != 1) { printf("usage: logs               how much room the logs of programs take, and the largest\n       logs limit <GB>    how much they may take together; then the oldest go. It is 20 GB if nothing else is said\n"); return 1; }
    { const char *h = "/home"; if (sys.readonly || !home_path(&h)) { printf("That needs /home on STDfs.\n"); return 1; } } begin(); while (next_()); size_(a, last_sum); size_(b, logs_limit()); printf("Logs take " T_HI "%s" T_TEXT " of at most %s.", a, b); if (ngone) { size_(a, gone_); printf(" %d old ones were deleted now, %s.", ngone, a); } printf("\n");
    size_(a, last_kept); printf(T_SUB "%s of it are your chats with Claude Code. They are never deleted." T_TEXT "\n", a); qsort(l_, nl, sizeof *l_, bigger); for (i = 0; i < nl && i < 10 && l_[i].size >= 1 << 20; i++) size_(a, l_[i].size), printf("%10s  %s\n", a, l_[i].p); return 0;
}
int c_ssd(int c, char **v); void logs_init(void) { add_command("disk", "how the drives are asked, and how fast: disk [test | own off|read|all]", c_ssd); add_command("logs", "how much room logs take, and how much they may: logs [limit <GB>]", c_logs); }
