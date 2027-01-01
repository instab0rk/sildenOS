/* Sleep. This laptop's firmware cannot bring sildenOS back from a hardware sleep, so sleeping means: save
 * everything (tab, folders, the open file with unsaved changes, the terminal, what each live script asks to keep),
 * switch off, and come back to exactly that on the next start. With "Flip to Start" in the firmware setup,
 * opening the lid switches the laptop on. */
#include "kernel.h"
#define SES "/system/session.cfg"
static struct { char *k, *v; } kv[200]; static int nkv, resumed;
typedef struct { void *owner; void (*fn)(void *); void *arg; } Hook; static Hook hooks[32]; static int nhooks;

const char *session_get(const char *k) { int i; for (i = 0; i < nkv; i++) if (!strcmp(kv[i].k, k)) return kv[i].v; return 0; }
void session_set(const char *k, const char *v) {
    int i; for (i = 0; i < nkv && strcmp(kv[i].k, k); i++);
    if (i == nkv) { if (nkv == 200) return; kv[nkv++].k = strdup(k); } else free(kv[i].v);
    kv[i].v = strdup(v);
}
void session_on_sleep(void *owner, void (*fn)(void *), void *arg) { if (nhooks < 32) { hooks[nhooks].owner = owner; hooks[nhooks].fn = fn; hooks[nhooks++].arg = arg; } }
void session_forget(void *owner) { int i, j; for (i = j = 0; i < nhooks; i++) if (hooks[i].owner != owner) hooks[j++] = hooks[i]; nhooks = j; }
int session_resumed(void) { return resumed; }

static int write_ses(int resume) {
    int i, n = 0, cap = 64; char *b, *p;
    for (i = 0; i < nkv; i++) cap += strlen(kv[i].k) + strlen(kv[i].v) + 2;
    b = malloc(cap); n = sprintf(b, "resume=%d\n", resume);
    for (i = 0; i < nkv; i++) { n += sprintf(b + n, "%s=", kv[i].k); for (p = kv[i].v; *p; p++) b[n++] = *p == '\n' ? 31 : *p; b[n++] = '\n'; }   /* newlines inside values travel as 0x1f */
    i = write_file(SES, b, n); free(b); return i;
}
void session_load(void) {
    char *t = read_file(SES, 0), *p, *e, *q;
    if (!t) return;
    if (strncmp(t, "resume=1", 8)) { free(t); return; }
    for (p = strchr(t, '\n'), p = p ? p + 1 : t + strlen(t); *p; p = e) {
        if ((e = strchr(p, '\n'))) *e++ = 0; else e = p + strlen(p);
        if ((q = strchr(p, '='))) { char *v; *q = 0; for (v = q + 1; *v; v++) if (*v == 31) *v = '\n'; session_set(p, q + 1); }
    }
    free(t); resumed = 1;
    write_ses(0);                                                /* a crash while waking up must not wake up again */
}
void tiles_save(void), tiles_restore(void); void hist_save(void); void hist_load(void);
void session_done(void) {
    const char *v;
    if ((v = session_get("tab"))) go_tab(v);
    tiles_restore();
    if ((v = session_get("cwd")) && exists(v) == 2) strncpy(sys.cwd, v, 255);
    hist_load();
    remove_path(SES); remove_path("/system/session.term"); remove_path("/system/session.hist");
}
struct hk { Hook *h; };
static int do_hook(void *a) { Hook *h = a; h->fn(h->arg); return 0; }
static int leave(const char *why, const char *say, int type) {
    Clock c = now(); char d[40]; int i, ok = 1;
    printf(T_HI "%s" T_TEXT " (%s) ...\n", say, why); redraw();
    if (!sys.readonly && !sys.safemode) {
        for (i = 0; i < nhooks; i++) guarded(do_hook, &hooks[i], "saving");
        tiles_save(); session_set("tab", sys.tab == DESK2 ? "TERMINAL" : sys.tabs[sys.tab].name); session_set("cwd", sys.cwd);
        snprintf(d, 40, "%04d-%02d-%02d %02d:%02d", c.year, c.month, c.day, c.hour, c.min); session_set("slept", d);
        ed_session(1); term_save("/system/session.term"); hist_save();
        ok = write_ses(1);
    }
    if (!ok) { printf(T_BAD "Could not save the session; not going to sleep." T_TEXT "\n"); return 0; }
    BS->Stall(400000);
    reboot(type);
    return 1;
}
int go_sleep(const char *why) { return leave(why, "Going to sleep", 2); }
int go_again(const char *why) { return leave(why, "Everything is saved, and the PC starts anew", 0); }      /* and comes back as it was */
int c_sleep(int c, char **v) { return !go_sleep("sleep command"); }
