/* The programs on this PC that are more than a folder in /home/programs: Firefox, Steam and Discord, the games that Steam has here or on another drive, and programs for Linux that lie in /home/downloads, /home/apps and
 * /home/.local/bin. PROGRAMS and the search window show them beside the others. Each has a name for commands:  steam   game:526870   file:/home/downloads/x.AppImage
 *   programs scan            looks for them; the list is kept in /system/apps.cfg, so that nothing has to be looked for at the start
 *   programs start <name>    programs uninstall <name> [yes]
 * Nothing on another drive is ever changed: a game there can only be uninstalled by the Windows that it belongs to.
 * Test: tests/host/apps_test.sh */
#include "kernel.h"
#define LIST "/system/apps.cfg"
#define STEAM "/home/.games/steam/.local/share/Steam"
typedef struct { char id[300], name[90]; int kind; } App_; enum { BIG, GAME, AWAY, FILE_ };      /* AWAY: a game on another drive */
static App_ *app; static int napp, capp, read_; static u64 at_;
int linux_app(int k), sure_; void steam_play(const char *what); int games_at(int i, char *dir, int n, int *away); void firefox_open(const char *what); void spot_command(const char *c, int show);
static void put_(const char *id, const char *name, int kind) { App_ *a; if (strlen(id) > 290 || !*name) return; if (napp == capp) { if (!(a = realloc(app, (capp + 64) * sizeof *a))) return; app = a; capp += 64; } a = &app[napp++]; snprintf(a->id, sizeof a->id, "%s", id); snprintf(a->name, sizeof a->name, "%s", name); a->kind = kind; }
static void big(void) { if (exists("/home/.firefox/app/firefox") == 1) put_("firefox", "Firefox", BIG); if (exists(STEAM "/steamrt64/steam") == 1) put_("steam", "Steam", BIG); if (exists("/home/.discord/version") == 1) put_("discord", "Discord", BIG); }
/* the word after a key, as Steam writes it:  "name"  "Satisfactory" */
int acf_word(const char *t, const char *key, char *o, int cap) {
    const char *p = t; int n = (int)strlen(key), k = 0; for (; (p = strchr(p, '"')); ) { const char *a = ++p; while (*p && *p != '"') p += *p == '\\' && p[1] ? 2 : 1; if (!*p) return 0; if (p - a == n && !strnicmp(a, key, n)) { p++; while (*p == ' ' || *p == '\t') p++; if (*p != '"') continue; for (p++; *p && *p != '"' && k < cap - 1; p++) { if (*p == '\\' && p[1]) p++; if ((u8)*p >= 32) o[k++] = *p; } while (k && ((u8)o[k - 1] & 0xC0) == 0x80 && *p != '"') k--; o[k] = 0; return k; } p++; }
    return 0;
}
/* no game, though Steam lists it as one */
static int helper_(const char *n) { return !strncmp(n, "Steam Linux Runtime", 19) || !strncmp(n, "Steamworks Common", 17) || !strncmp(n, "Proton ", 7); }
static void games(void) {
    char d[420], p[700], id[24], n[90], f[16], x[40]; int i, k, m, away; for (i = 0; games_at(i, d, sizeof d, &away); i++) { Entry *e = 0; m = list_dir(d, &e);
        for (k = 0; k < m; k++) { char *t, *z; size_t l; int j; if (e[k].dir || strnicmp(e[k].name, "appmanifest_", 12) || e[k].size > 1 << 20) continue; snprintf(p, sizeof p, "%s/%s", d, e[k].name); if (!(t = read_file(p, &l))) continue;
            if (acf_word(t, "appid", id, sizeof id) && acf_word(t, "name", n, sizeof n) && acf_word(t, "StateFlags", f, sizeof f) && atoi(f) & 4 && !helper_(n)) { for (z = id; isdigit((u8)*z); z++); snprintf(x, sizeof x, "game:%s", id); for (j = 0; j < napp && strcmp(app[j].id, x); j++); if (!*z && j == napp) put_(x, n, away ? AWAY : GAME); } free(t); }
        if (m >= 0) free(e); }
}
/* a program for Linux: an AppImage, or a file that begins as programs do and is no library */
static int runs_(const char *p, const char *n) { EFI_FILE *f; u8 b[20]; u64 k = 20; int l = (int)strlen(n), ok; if (l > 9 && !stricmp(n + l - 9, ".AppImage")) return 1; if (strstr(n, ".so") || strchr(n, '"') || !(f = file_open(p, 0))) return 0; ok = !EFI_ERR(f->Read(f, &k, b)) && k == 20 && !memcmp(b, "\177ELF\2", 5) && (b[16] == 2 || b[16] == 3) && b[18] == 62; f->Close(f); return ok; }
static void files(const char *d, int deep) {
    Entry *e = 0; int i, n = list_dir(d, &e); char p[700], x[720], *z; if (n < 0) return;
    for (i = 0; i < n && napp < 600; i++) { if (e[i].name[0] == '.' || snprintf(p, sizeof p, "%s/%s", d, e[i].name) > 280 || strpbrk(p, "\"\\\n\t")) continue; if (e[i].dir) { if (deep) files(p, deep - 1); continue; } if (e[i].size < 4096 || !runs_(p, e[i].name)) continue; snprintf(x, sizeof x, "file:%s", p); { char n_[90]; snprintf(n_, sizeof n_, "%s", e[i].name); if ((z = strrchr(n_, '.')) && !stricmp(z, ".AppImage")) *z = 0; put_(x, n_, FILE_); } }
    free(e);
}
static int order(const void *a, const void *b) { const App_ *x = a, *y = b; int k = (x->kind == AWAY ? GAME : x->kind) - (y->kind == AWAY ? GAME : y->kind); return k ? k : stricmp(x->name, y->name); }
int apps_scan(void) {
    char *b, *o; int i; u64 t = ticks_ms(); napp = 0; big(); games(); files("/home/apps", 2); files("/home/downloads", 1); files("/home/.local/bin", 0); if (napp) qsort(app, napp, sizeof *app, order); read_ = 1; at_ = ticks_ms();
    if ((o = b = malloc((size_t)napp * 400 + 16))) { *o = 0; for (i = 0; i < napp; i++) if (app[i].kind != BIG) o += sprintf(o, "%d\t%s\t%s\n", app[i].kind, app[i].id, app[i].name); if (!sys.readonly) write_file(LIST, b, strlen(b)); free(b); } klog("programs: %d found in %d ms\n", napp, (int)(ticks_ms() - t)); return napp;
}
/* the list as it was found last; what has been deleted since is left out. Firefox, Steam and Discord are looked at each time */
static void have(void) {
    char *t, *p, *e; if (read_ && ticks_ms() - at_ < 2000) return; at_ = ticks_ms(); napp = 0; big(); read_ = 1; if (!(t = read_file(LIST, 0))) return;
    for (p = t; *p; p = e) { char *a, *b; if ((e = strchr(p, '\n'))) *e++ = 0; else e = p + strlen(p); if (!(a = strchr(p, '\t')) || !(b = strchr(a + 1, '\t'))) continue; *a++ = 0; *b++ = 0; if (atoi(p) < GAME || atoi(p) > FILE_ || (!strncmp(a, "file:", 5) && exists(a + 5) != 1)) continue; put_(a, b, atoi(p)); } free(t);
}
/* for the windows: number i. kind: "program", "game", "game away", "linux program" */
int apps_at(int i, const char **id, const char **name, const char **kind, int *runs) { static const char *const k[] = { "program", "game", "game away", "linux program" }; if (!i) have(); if (i < 0 || i >= napp) return 0; *id = app[i].id; *name = app[i].name; *kind = k[app[i].kind]; *runs = app[i].kind == BIG && linux_app(*app[i].id == 'f' ? 0 : *app[i].id == 's' ? 1 : 2); return 1; }
int apps_known(void) { return exists(LIST) == 1; }
static App_ *who(const char *n) { int i; have(); for (i = 0; i < napp; i++) if (!stricmp(app[i].id, n)) return &app[i]; for (i = 0; i < napp; i++) if (!stricmp(app[i].name, n)) return &app[i]; return 0; }
int apps_start(const char *n) {
    App_ *a = who(n); char c[760]; if (!a) { printf(T_BAD "There is no program %s." T_TEXT " " T_HI "programs scan" T_TEXT " looks for new ones.\n", n); return 1; }
    if (a->kind == BIG) { if (*a->id == 'f') { firefox_open(0); return 0; } snprintf(c, sizeof c, "%s", a->id); return run_command(c); }
    if (a->kind != FILE_) { char u[60]; snprintf(u, sizeof u, "steam://rungameid/%s", a->id + 5); klog("programs: %s by Steam\n", a->name); steam_play(u); return 0; }
    snprintf(c, sizeof c, "lx \"%s\"%s", a->id + 5, strlen(a->id) > 14 && !stricmp(a->id + strlen(a->id) - 9, ".AppImage") ? " --appimage-extract-and-run" : ""); spot_command(c, 1); return 0;
}
static int asks(const char *q) { char *a; if (sure_) return 1; a = read_line(q); return *a == 'y' || *a == 'Y'; }
/* yes: PROGRAMS has asked already */
int apps_remove(const char *n, int yes) {
    App_ *a; char q[500], c[760], id[40], real[200]; int r, was = sure_, find_program(const char *name, char *real, int n); int own = !strnicmp(n, "own:", 4); if (own || !(a = who(n))) {
        if (own) n += 4; if (!find_program(n, real, sizeof real)) { printf(T_BAD "There is no program %s." T_TEXT "\n", n); return 1; } snprintf(c, sizeof c, "/home/programs/%s", real); snprintf(q, sizeof q, T_HI "Are you sure you want to uninstall %s? It goes to the trash, with what it has kept. (y/n) ", real); if (!yes && !asks(q)) { printf("Nothing was changed.\n"); return 0; }
        { char *v[] = { "programs", "boot", real, "off", 0 }, *t; size_t l; int c_programs(int c, char **v); capture(0, 0); c_programs(4, v); v[1] = "stop"; c_programs(3, v); capture(&t, &l); free(t); } r = trash_put(c, id, sizeof id); printf(r ? "%s is uninstalled. It lies in the trash.\n" : T_BAD "%s could not be moved to the trash." T_TEXT "\n", real); return !r; }
    if (a->kind == AWAY) { printf("%s lies on another drive, which sildenOS only reads. Uninstall it where it was installed.\n", a->name); return 1; }
    if (a->kind == GAME) { char u[60]; snprintf(u, sizeof u, "steam://uninstall/%s", a->id + 5); printf("Steam asks whether %s shall go.\n", a->name); steam_play(u); return 0; }
    if (a->kind == BIG && linux_app(*a->id == 'f' ? 0 : *a->id == 's' ? 1 : 2)) { printf("%s is running: quit it first.\n", a->name); return 1; }
    snprintf(q, sizeof q, T_HI "Are you sure you want to uninstall %s?%s (y/n) ", a->name, *a->id == 's' ? " Its games on this disk, their saved games and the sign-in go too, for good." : a->kind == BIG ? " What it has kept, and its sign-ins, go too, for good." : " It goes to the trash."); if (!yes && !asks(q)) { printf("Nothing was changed.\n"); return 0; }
    if (a->kind == FILE_) { char nm[90]; strcpy(nm, a->name); snprintf(c, sizeof c, "%s", a->id + 5); r = trash_put(c, id, sizeof id); at_ = 0; printf(r ? "%s is uninstalled. It lies in the trash.\n" : T_BAD "%s could not be moved to the trash." T_TEXT "\n", nm); return !r; }
    sure_ = 1; if (*a->id == 'f') { int firefox_remove(void); r = firefox_remove(); } else { snprintf(c, sizeof c, "%s remove", a->id); r = run_command(c); } sure_ = was; at_ = 0; return r;
}
