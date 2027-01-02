/* Games of Steam that are on another drive of this PC, such as the one of Windows ("drives add"): Steam's libraries on it become libraries of the Steam here.
 * All that Steam gets to see of such a drive are its folders `steamapps`, under /home/.games/steam/drives/<name>. They are only read. What Steam and the games change, and what they delete, goes to the folder of that
 * name on sildenOS' own disk, which lies on top (lxfs.c); there is no way from there to the drive. This here looks for them and tells Steam, each time before it starts.
 * Tests: tests/host/gamelib_test.sh, tests/vm/gamelib.py */
#include "kernel.h"
#include "lx.h"
#define HOME "/home/.games/steam/drives"
#define STEAM "/home/.games/steam/.local/share/Steam"
static struct { char from[300], name[80]; } lib[LX_MOUNTS]; static int nlib, looked_;
/* as a name of a folder, and in quotes in Steam's list, it can have nothing special in it */
static void name_of(char *o, int cap, const char *p) { int n = 0; for (; *p && n < cap - 1; p++) { int ok = (*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') || (*p >= '0' && *p <= '9') || *p == '_'; if (ok) o[n++] = *p; else if (n && o[n - 1] != '-') o[n++] = '-'; } while (n && o[n - 1] == '-') n--; o[n] = 0; }
/* not worth a look, and large: looking through them takes long */
static int dull(const char *n) { static const char *const no[] = { "Windows", "Windows.old", "Users", "ProgramData", "Recovery", "PerfLogs", "System Volume Information", "WindowsApps", "steamapps", 0 }; int i; if (n[0] == '$' || n[0] == '.') return 1; for (i = 0; no[i]; i++) if (!stricmp(n, no[i])) return 1; return 0; }
static void look(const char *d, int deep) {
    Entry *e = 0; int i, n = list_dir(d, &e), here = 0, k; char q[300]; if (n < 0) return; looked_++;
    for (i = 0; i < n; i++) if (e[i].dir && !stricmp(e[i].name, "steamapps")) here = 1;
    if (here && nlib < LX_MOUNTS && strlen(d) < 280) { snprintf(lib[nlib].from, sizeof lib[0].from, "%s/steamapps", d); name_of(lib[nlib].name, 70, d + 8); for (k = 0, i = 0; i < nlib; i++) k += !stricmp(lib[i].name, lib[nlib].name); if (!k && lib[nlib].name[0]) nlib++; }
    else if (deep && !here) for (i = 0; i < n && nlib < LX_MOUNTS && looked_ < 600; i++) if (e[i].dir && !dull(e[i].name) && snprintf(q, sizeof q, "%s/%s", d, e[i].name) < (int)sizeof q) look(q, deep - 1);
    free(e);
}
/* Steam's list of its libraries: ours that are not there now are taken out (else it would fetch all games anew into an empty folder), those that are new come in. Everything else stays as it is */
static const char *word(const char *p, const char **a, int *n) { while (*p && *p != '"') p++; if (!*p) return 0; *a = ++p; while (*p && *p != '"') p += *p == '\\' && p[1] ? 2 : 1; if (!*p) return 0; *n = (int)(p - *a); return p + 1; }
static const char *block(const char *p) { int deep = 0; for (; *p; p++) { if (*p == '"') { for (p++; *p && *p != '"'; p++) if (*p == '\\' && p[1]) p++; if (!*p) return 0; } else if (*p == '{') deep++; else if (*p == '}' && !--deep) return p + 1; } return 0; }
char *games_list(const char *t) {                                             /* the new list, malloc'ed. 0: this is not one that we understand, so it is left alone */
    const char *p, *q, *a, *e; int n, no = 0, i, had[LX_MOUNTS] = { 0 }; size_t cap = strlen(t) + 400 + LX_MOUNTS * 200, l; char *o = malloc(cap); if (!o) return 0;
    if (!(p = word(t, &a, &n)) || n != 16 || strnicmp(a, "libraryfolders", 14)) { if (!p || n != 14 || strnicmp(a, "libraryfolders", 14)) { free(o); return 0; } } while (*p && *p != '{') p++; if (!*p) { free(o); return 0; } p++; l = (size_t)(p - t); memcpy(o, t, l);
    for (;;) {
        const char *s = p; while (*p && *p != '"' && *p != '}') p++; if (*p != '"') break; if (!(q = word(p, &a, &n))) { free(o); return 0; } while (*q == ' ' || *q == '\t' || *q == '\r' || *q == '\n') q++;
        if (*q != '{') { if (!(e = word(q, &a, &n))) { free(o); return 0; } memcpy(o + l, s, (size_t)(e - s)); l += (size_t)(e - s); p = e; continue; }      /* a value, not a library */
        if (!(e = block(q))) { free(o); return 0; } { char b[120], *k; int ours = -1, mine = 0; if (n < 9) { int x = 0, y; for (y = 0; y < n; y++) x = a[y] >= '0' && a[y] <= '9' && x >= 0 ? x * 10 + a[y] - '0' : -1; if (x >= no) no = x + 1; }
            for (k = (char *)q; (k = strstr(k, "\"" HOME "/")) && k < e; k++) { const char *z = k + 1 + sizeof HOME, *w; for (w = z; *w && *w != '"'; w++); snprintf(b, sizeof b, "%.*s", (int)(w - z > 100 ? 100 : w - z), z); mine = 1; for (i = 0; i < nlib; i++) if (!strcmp(lib[i].name, b)) ours = i; break; }
            if (!mine || (ours >= 0 && !had[ours])) { if (ours >= 0) had[ours] = 1; memcpy(o + l, s, (size_t)(e - s)); l += (size_t)(e - s); } } p = e;
    }
    for (i = 0; i < nlib; i++) if (!had[i]) l += (size_t)snprintf(o + l, cap - l, "\n\t\"%d\"\n\t{\n\t\t\"path\"\t\t\"" HOME "/%s\"\n\t}", no++, lib[i].name);
    while (*p && *p != '}') p++; snprintf(o + l, cap - l, "\n%s", *p ? p : "}\n"); return o;
}
static void tell(const char *file, int make) {
    size_t n; char *t = read_file(file, &n), *o; if (!t) { if (!make || !nlib) return; t = strdup("\"libraryfolders\"\n{\n\t\"0\"\n\t{\n\t\t\"path\"\t\t\"" STEAM "\"\n\t}\n}\n"); if (!t) return; }
    if ((o = games_list(t)) && strcmp(o, t) && !write_file(file, o, strlen(o))) klog("steam: the list of its libraries could not be written\n"); else if (!o) klog("steam: %s is not understood, and stays as it is\n", file); free(o); free(t);
}
int games_on(const char *drive) { nlib = looked_ = 0; look(drive, 3); return nlib; }      /* how many libraries */
/* for the list of programs (apps.c): the folders with Steam's notes about its games, ours first. What Steam has is known once it has started; otherwise the drives are looked through, and nothing is given to Steam */
int games_at(int i, char *dir, int n, int *away) {
    if (!i) { *away = 0; snprintf(dir, n, "%s", STEAM "/steamapps"); if (!nlib) { Entry *e = 0; int k, m = list_dir("/drives", &e); char p[400]; looked_ = 0; for (k = 0; k < m; k++) if (e[k].dir && strcmp(e[k].name, "sildenOS")) { snprintf(p, sizeof p, "/drives/%s", e[k].name); look(p, 3); } if (m >= 0) free(e); } return 1; }
    if (i > nlib) return 0; *away = 1; snprintf(dir, n, "%s", lib[i - 1].from); return 1;
}
/* before Steam starts: on the main core */
void games_drives(void) {
    Entry *e = 0; int i, n; u64 t = ticks_ms(); char p[400]; nlib = looked_ = 0; lx_mounts(0, 0); n = list_dir("/drives", &e); for (i = 0; i < n; i++) if (e[i].dir && strcmp(e[i].name, "sildenOS")) { snprintf(p, sizeof p, "/drives/%s", e[i].name); look(p, 3); } if (n >= 0) free(e);
    if (nlib) make_dir(HOME); for (i = 0; i < nlib; i++) { snprintf(p, sizeof p, HOME "/%s", lib[i].name); make_dir(p); strcat(p, "/steamapps"); make_dir(p); if (exists(p) != 2) { klog("steam: %s could not be made\n", p); lib[i--] = lib[--nlib]; continue; } }
    for (i = 0; i < nlib; i++) { Entry *g = 0; int k, m = list_dir(lib[i].from, &g), c = 0; snprintf(p, sizeof p, HOME "/%s/steamapps", lib[i].name); lx_mounts(p, lib[i].from); for (k = 0; k < m; k++) c += !g[k].dir && !strnicmp(g[k].name, "appmanifest_", 12); if (m >= 0) free(g); klog("steam: the library %s has %d games\n", lib[i].from, c); }
    if (exists(STEAM) == 2) { make_dir(STEAM "/config"); tell(STEAM "/config/libraryfolders.vdf", 1); tell(STEAM "/steamapps/libraryfolders.vdf", 0); } if (n > 0) klog("steam: looked for games on %d drives in %d ms\n", n, (int)(ticks_ms() - t));
}
