/* The trash: what is deleted in /home or /src goes to /system/trash first, one folder for each, and can be put back for 30 days. A folder there is called after
 * the time (20261226-143001-1) and has two things in it: from.txt, where it was, and f, the folder with the file itself. Firefox does not see it. */
#include "kernel.h"
#define BIN "/system/trash"
int file_rename(const char *from, const char *to);
/* days, counted from 1970-01-01 */
i64 day_no(int y, int m, int d) { i64 era; int yoe, doy; y -= m <= 2; era = y / 400; yoe = (int)(y - era * 400); doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1; return era * 146097 + yoe * 365 + yoe / 4 - yoe / 100 + doy - 719468; }
int trash_wants(const char *p) { return !strnicmp(p, "/home/", 6) || !strnicmp(p, "/src/", 5); }
/* 1: done, and id says where it went */
int trash_put(const char *path, char *id, int n) {
    char a[512], d[600], to[1200]; int i; Clock c = now(); char *b; abs_path(a, path); if (sys.readonly || !trash_wants(a) || !exists(a) || !(b = strrchr(a, '/')) || !b[1]) return 0;
    for (i = 1; i < 1000; i++) { snprintf(id, n, "%04d%02d%02d-%02d%02d%02d-%d", c.year, c.month, c.day, c.hour, c.min, c.sec, i); snprintf(d, sizeof d, BIN "/%s", id); if (!exists(d)) break; }
    snprintf(to, sizeof to, "%s/f", d); if (!make_dir(to)) return 0; snprintf(to, sizeof to, "%s/from.txt", d); if (!write_file(to, a, strlen(a))) { remove_path(d); return 0; }
    snprintf(to, sizeof to, "%s/f/%s", d, b + 1); if (strlen(to) > 500 || !file_rename(a, to)) { if (!exists(to) || exists(a)) remove_path(d); return 0; } klog("trash: %s\n", a); return 1;
}
/* number i, the newest is 0: its id, where it was, whether it is a folder. 0 when there are no more */
static Entry *le; static int ln;
int trash_list(void) { free(le); le = 0; ln = list_dir(BIN, &le); if (ln < 0) ln = 0, le = 0; return ln; }
int trash_get(int i, char *id, char *from, int *dir) {
    char p[600], *t; if (i < 0 || i >= ln) return 0; snprintf(id, 40, "%s", le[ln - 1 - i].name); snprintf(p, sizeof p, BIN "/%s/from.txt", id); t = read_file(p, 0); snprintf(from, 512, "%s", t ? t : "?"); free(t);
    { char *b = strrchr(from, '/'); snprintf(p, sizeof p, BIN "/%s/f/%s", id, b ? b + 1 : ""); *dir = b ? exists(p) == 2 : 0; } return 1;
}
static int good(const char *id) { return *id && strlen(id) < 40 && !strchr(id, '/') && !strchr(id, '.'); }
/* to: where it is now; another name when the old one is taken */
int trash_back(const char *id, char *to, int n) {
    char p[600], f[1200], from[512], *t, *b, *dot; int i, ok; if (!good(id) || sys.readonly) return 0; snprintf(p, sizeof p, BIN "/%s/from.txt", id); if (!(t = read_file(p, 0))) return 0; snprintf(from, sizeof from, "%s", t); free(t); if (!trash_wants(from) || !(b = strrchr(from, '/'))) return 0;
    snprintf(f, sizeof f, BIN "/%s/f/%s", id, b + 1); if (!exists(f)) return 0; *b = 0; if (exists(from) != 2 && !make_dir(from)) return 0; *b = '/'; snprintf(to, n, "%s", from); dot = strrchr(b, '.'); if (dot == b + 1) dot = 0;
    for (i = 2; exists(to) && i < 1000; i++) if (dot) snprintf(to, n, "%.*s-%d%s", (int)(dot - from), from, i, dot); else snprintf(to, n, "%s-%d", from, i);
    ok = file_rename(f, to); if (ok) { snprintf(p, sizeof p, BIN "/%s", id); remove_path(p); klog("trash: back to %s\n", to); } return ok;
}
int trash_drop(const char *id) { char p[100]; if (id ? !good(id) : 0) return 0; if (!id) return exists(BIN) ? remove_path(BIN) : 1; snprintf(p, sizeof p, BIN "/%s", id); return remove_path(p); }
/* once after the start: away with what is older than 30 days */
void trash_tick(void) {
    static int done; int i, y, m, d; Clock c; if (done || ticks_ms() < 40000 || sys.safemode || sys.installer || sys.readonly) return; done = 1; c = now(); if (c.year < 2025) return;
    for (i = trash_list() - 1; i >= 0; i--) { const char *s = le[i].name; if (strlen(s) < 15 || s[8] != '-') continue; y = atoi(s) / 10000; m = atoi(s) / 100 % 100; d = atoi(s) % 100; if (y > 2024 && day_no(c.year, c.month, c.day) - day_no(y, m, d) > 30) trash_drop(s), klog("trash: %s was there for 30 days\n", s); }
}
int c_trash(int c, char **v) {
    char id[40], from[512], to[600]; int i, dir, n = trash_list(), k = c > 2 ? atoi(v[2]) : 1;
    if (c == 2 && !strcmp(v[1], "empty")) { if (!trash_drop(0)) { printf(T_BAD "Not everything could be deleted." T_TEXT "\n"); return 1; } printf("%d deleted for good.\n", n); fs_stat(); return 0; }
    if (c > 1 && (!strcmp(v[1], "back") || (c > 2 && !strcmp(v[1], "delete")))) {
        if (c > 2 && !k) { for (k = 0; k < n; k++) { char *b; trash_get(k, id, from, &dir); b = strrchr(from, '/'); if (b && !stricmp(b + 1, v[2])) break; } k++; }
        if (!trash_get(k - 1, id, from, &dir)) { printf("That is not in the trash.\n"); return 1; } if (v[1][0] == 'd') { i = trash_drop(id); printf(i ? "Deleted for good: %s\n" : "%s could not be deleted\n", from); return !i; }
        if (!trash_back(id, to, sizeof to)) { printf(T_BAD "%s could not be put back." T_TEXT "\n", from); return 1; } printf("Back again: " T_HI "%s" T_TEXT "\n", to); if (!strnicmp(to, "/src", 4)) src_diff(0); return 0;
    }
    if (c > 1) { printf("usage: trash                       what is in it, the newest first\n       trash back [number | name]  put it back (without a number: the last one)\n       trash delete <number>       delete it for good\n       trash empty\n"); return 1; }
    if (!n) { printf("The trash is empty.\n"); return 0; }
    for (i = 0; i < n && trash_get(i, id, from, &dir); i++) printf(T_HI "%3d" T_SUB "  %.4s-%.2s-%.2s %.2s:%.2s  " T_TEXT "%s%s\n", i + 1, id, id + 4, id + 6, id + 9, id + 11, from, dir ? "/" : ""); printf(T_SUB "trash back <number> puts one back, trash empty deletes them all. After 30 days they go by themselves." T_TEXT "\n"); return 0;
}
