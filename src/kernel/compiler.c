/* TinyCC inside the kernel: live programs, live modules and rebuilding the OS itself. */
#define ONE_SOURCE 1
#include "../vendor/tcc/libtcc.c"
#undef free
#undef malloc
#undef realloc
#undef strdup
#undef snprintf
#undef vsnprintf
#undef strtoull
#undef strtoll
#undef inline
/* tcc.h and efi.h never meet: only the public interface is needed here */
#include "silden.h"
extern Sys sys; extern int *nobreak;
int guarded(int (*fn)(void *), void *arg, const char *what);
void close_all(void); void unregister(void *owner); void abs_path(char *o, const char *p); int stricmp(const char *, const char *);
char cc_errfile[256], cc_errmsg[256]; int cc_errline; void *cur_owner;

typedef struct Mod { char path[256]; TCCState *s; struct Mod *next; CmdFn main; } Mod;
static Mod *mods;

extern const struct { const char *name; void *fn; } exports[];

static void on_error(void *opaque, const char *msg) {
    const char *p = msg, *q; int warn = strstr(msg, "warning:") != 0;
    if (!strncmp(p, "In file included", 16) && (q = strrchr(p, '\n'))) p = q + 1;
    if (!cc_errline && !warn && (q = strchr(p, ':')) && isdigit((u8)q[1])) {
        int n = (int)(q - p); if (n > 255) n = 255;
        memcpy(cc_errfile, p, n); cc_errfile[n] = 0; cc_errline = atoi(q + 1); snprintf(cc_errmsg, sizeof cc_errmsg, "%s", (q = strstr(q, "error: ")) ? q + 7 : p);
    }
    printf("%s%s" T_TEXT "\n", warn ? T_GW : T_BAD, msg);
}
static TCCState *new_state(void) {
    TCCState *s = tcc_new();
    cc_errline = 0; cc_errfile[0] = cc_errmsg[0] = 0;
    tcc_set_error_func(s, 0, on_error);
    return s;
}
/* compile one live file into memory; 0 on error */
static TCCState *build_live(const char *path, const char *src) {
    TCCState *s = new_state(); int i, bad; char *t, *b = (char *)src;
    (*nobreak)++;
    tcc_set_options(s, "-nostdlib -nostdinc");
    tcc_set_output_type(s, TCC_OUTPUT_MEMORY);
    tcc_add_include_path(s, "/src/kernel"); tcc_add_include_path(s, "/src/lib/include"); tcc_add_include_path(s, "/src/vendor/tcc/include");
    tcc_define_symbol(s, "SILDEN_LIVE", "1");
    for (i = 0; exports[i].name; i++) tcc_add_symbol(s, exports[i].name, exports[i].fn);
    if (!b) b = read_file(path, 0);
    if (!b) { printf(T_BAD "cannot read %s" T_TEXT "\n", path); tcc_delete(s); (*nobreak)--; return 0; }
    t = malloc(strlen(b) + 400);
    sprintf(t, "#line 1 \"%s\"\n%s", path, b);
    bad = tcc_compile_string(s, t) < 0 || tcc_relocate(s) < 0;
    free(t); if (b != src) free(b);
    close_all(); (*nobreak)--;
    if (bad) { tcc_delete(s); return 0; }
    return s;
}

struct call { CmdFn fn; int argc; char **argv; void (*init)(void); };
static int do_call(void *a) { struct call *c = a; if (c->init) { c->init(); return 0; } return c->fn(c->argc, c->argv); }

int is_wren(const char *p); int wren_load(const char *path, const char *src); int wren_run(const char *path, const char *src, int argc, char **argv); void wren_unload(const char *path); int wren_modules(char names[][64], int max);
int cc_is_c_module(void *o) { Mod *m; for (m = mods; m; m = m->next) if (m == (Mod *)o) return 1; return 0; }
int lang_of(const char *path), lang_run(const char *path, const char *src, int argc, char **argv);          /* Python, JavaScript, Lua: lang/ */
int is_elf(const char *path), lx_run(const char *path, int argc, char **argv);            /* programs for Linux: lx.c */
int cc_run(const char *path, const char *src, int argc, char **argv) {
    if (!src && !is_wren(path) && lang_of(path) < 0 && is_elf(path)) { if (strnicmp(path, "/home/", 6) && strnicmp(path, "/programs/", 10)) { printf("Programs for Linux have to be in /home or /programs: they see nothing else of this PC.\n"); return 1; } return lx_run(path, argc, argv); }
    if (is_wren(path)) return wren_run(path, src, argc, argv); if (lang_of(path) >= 0) return lang_run(path, src, argc, argv);
 {
    TCCState *s = build_live(path, src); struct call c; int r; const char *n;
    if (!s) return -1;
    memset(&c, 0, sizeof c); c.argc = argc; c.argv = argv;
    if (!(c.fn = tcc_get_symbol(s, "main"))) { printf(T_BAD "%s has no main() to run" T_TEXT "\n", path); tcc_delete(s); return -1; }
    n = strrchr(path, '/'); r = guarded(do_call, &c, n ? n + 1 : path);
    tcc_delete(s);
    return r;
 }
}
static int mod_main(int argc, char **argv) { return 0; }

void cc_unload(const char *path) {
    Mod **pp, *m;
    if (is_wren(path)) { wren_unload(path); return; }
    for (pp = &mods; (m = *pp); pp = &m->next) if (!stricmp(m->path, path)) { unregister(m); *pp = m->next; tcc_delete(m->s); free(m); sys.nmodules--; return; }
}
/* load or replace a file from /src/live. The old version keeps running if the new one does not compile. */
int cc_load(const char *path, const char *src) {
    TCCState *s; Mod *m; struct call c; void *o = cur_owner; const char *n; char *dot; char name[64]; int r = 0; char a[512];
    abs_path(a, path);
    if (is_wren(a)) return wren_load(a, src);
    if (!(s = build_live(a, src))) return 0;
    memset(&c, 0, sizeof c);
    c.init = tcc_get_symbol(s, "init"); c.fn = tcc_get_symbol(s, "main");
    if (!c.init && !c.fn) { printf(T_BAD "%s: needs main() (command) or init() (module)" T_TEXT "\n", a); tcc_delete(s); return 0; }
    cc_unload(a);
    m = calloc(1, sizeof *m); strncpy(m->path, a, 255); m->s = s; m->next = mods; mods = m; sys.nmodules++;
    n = strrchr(a, '/'); n = n ? n + 1 : a; strncpy(name, n, 63); name[63] = 0; if ((dot = strchr(name, '.'))) *dot = 0;
    cur_owner = m;
    if (c.fn) add_command(strdup(name), "live program", c.fn);
    if (c.init) r = guarded(do_call, &c, name);
    cur_owner = o;
    if (r == -1000) { cc_unload(a); return 0; }
    return 1;
}
void (*load_step)(int i, int n, const char *name);
int cc_load_all(const char *dir, int stop) {
    Entry *e; int n = list_dir(dir, &e), i, bad = 0; char p[400], q[400]; u64 t = ticks_ms();
    for (i = 0; i < n; i++) if (!e[i].dir && ((strlen(e[i].name) > 2 && !stricmp(e[i].name + strlen(e[i].name) - 2, ".c")) || is_wren(e[i].name))) {
        /* modules come from the snapshot but answer to their /src/live name, so edits replace them */
        char *b; snprintf(p, sizeof p, "%s/%s", dir, e[i].name); snprintf(q, sizeof q, "/src/live/%s", e[i].name);
        if (load_step) load_step(i, n, e[i].name);
        if ((b = read_file(p, 0))) { if (!cc_load(q, b)) bad++; free(b); if (bad && stop) break; }
    }
    if (n >= 0) free(e); klog("live: %d files, %d ms\n", n, (int)(ticks_ms() - t));
    return bad;
}
int cc_modules(char names[][64], int max) { Mod *m; int n = wren_modules(names, max); for (m = mods; m && n < max; m = m->next) { const char *p = strrchr(m->path, '/'); strncpy(names[n++], p ? p + 1 : m->path, 63); } return n; }

/* Rebuild the kernel from srcdir. build.lst is the same list the Arch build script uses. */
int fib_on(void); void breathe(void);
int cc_kernel(const char *dir, const char *out) {
    char p[400], *l, *q, *e; TCCState *s; int bad = 0, n = 0; u64 t = ticks_ms();
    snprintf(p, sizeof p, "%s/build.lst", dir);
    if (!(l = read_file(p, 0))) { printf(T_BAD "cannot read %s" T_TEXT "\n", p); return 0; }
    s = new_state(); (*nobreak)++;
    for (q = l; *q; q = e + (*e != 0)) if (!(e = strchr(q, '\n'))) e = q + strlen(q);
        else if (*q == '-') { *e = 0; tcc_set_options(s, q); *e = '\n'; }
    tcc_set_output_type(s, TCC_OUTPUT_EXE);
    snprintf(p, sizeof p, "%s/kernel", dir); tcc_add_include_path(s, p);
    snprintf(p, sizeof p, "%s/lib/include", dir); tcc_add_include_path(s, p);
    snprintf(p, sizeof p, "%s/vendor/tcc/include", dir); tcc_add_include_path(s, p);
    snprintf(p, sizeof p, "%s/vendor/tcc", dir); tcc_add_include_path(s, p);
    for (q = l; *q; q = e + (*e != 0)) { if (!(e = strchr(q, '\n'))) e = q + strlen(q); if (q[0] == '+' && q[1] == 'I' && q[2] == ' ') { int k = (int)(e - q - 3); while (k && (q[3 + k - 1] == '\r' || q[3 + k - 1] == ' ')) k--; snprintf(p, sizeof p, "%s/%.*s", dir, k, q + 3); tcc_add_include_path(s, p); } }
    for (q = l; *q && !bad; q = e) {
        while (isspace((u8)*q)) q++;
        for (e = q; *e && *e != '\n' && *e != '\r'; e++);
        if (e == q || *q == '#' || *q == '-' || *q == '+') continue;
        snprintf(p, sizeof p, "%s/%.*s", dir, (int)(e - q), q);
        printf(T_SUB "  cc " T_TEXT "%.*s\n", (int)(e - q), q); flush();
        bad = tcc_add_file(s, p) < 0; n++; breathe();      /* between two files nothing of TinyCC is in use but s */
    }
    if (!bad) { printf(T_SUB "  ld " T_TEXT "%s\n", out); bad = tcc_output_file(s, out) < 0; }
    tcc_delete(s); if (!fib_on()) close_all(); free(l); (*nobreak)--;      /* in the background the open files may be those of somebody else */
    if (!bad) printf(T_OK "  built %d files in %d ms" T_TEXT "\n", n, (int)(ticks_ms() - t));
    return !bad;
}
