/* The list of programs (src/kernel/apps.c) on this PC, in a folder that stands for the disk: what is found, what is left out, and that nothing goes without a yes.  tests/host/apps_test.sh */
#define _GNU_SOURCE
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>
#include "apps_part.h"
static char root[200], ran[400], played[200], trashed[400]; static int bad, total, answer, asked, on_[3]; static char out_[9000]; Sys sys; static u64 clock_ = 5000;
static const char *at(const char *p) { static char b[4][900]; static int k; k = (k + 1) & 3; snprintf(b[k], 900, "%s%s", root, p); return b[k]; }
int exists(const char *p) { struct stat s; return stat(at(p), &s) ? 0 : S_ISDIR(s.st_mode) ? 2 : 1; }
int list_dir(const char *p, Entry **e) { DIR *d = opendir(at(p)); struct dirent *x; int n = 0; struct stat s; *e = 0; if (!d) return -1; *e = calloc(200, sizeof(Entry)); while ((x = readdir(d))) if (strcmp(x->d_name, ".") && strcmp(x->d_name, "..")) { char q[900]; snprintf(q, 900, "%s/%s", at(p), x->d_name); stat(q, &s); strcpy((*e)[n].name, x->d_name); (*e)[n].dir = S_ISDIR(s.st_mode); (*e)[n++].size = s.st_size; } closedir(d); return n; }
char *read_file(const char *p, size_t *n) { FILE *f = fopen(at(p), "rb"); char *b; size_t k; if (!f) return 0; b = calloc(1, 200000); k = fread(b, 1, 199999, f); fclose(f); if (n) *n = k; return b; }
int write_file(const char *p, const void *d, size_t n) { FILE *f = fopen(at(p), "wb"); fwrite(d, 1, n, f); fclose(f); return 1; }
static FILE *ff; static u64 f_read(void *t, u64 *n, void *b) { *n = fread(b, 1, *n, ff); return 0; } static u64 f_close(void *t) { fclose(ff); return 0; } static EFI_FILE file_; EFI_FILE *file_open(const char *p, int w) { if (!(ff = fopen(at(p), "rb"))) return 0; file_.Read = (void *)f_read; file_.Close = (void *)f_close; return &file_; }
int games_at(int i, char *d, int n, int *away) { if (i > 1) return 0; *away = i; strcpy(d, i ? "/drives/GAMES/steamapps" : "/home/.games/steam/.local/share/Steam/steamapps"); return 1; }
int linux_app(int k) { return on_[k]; } void steam_play(const char *w) { strcpy(played, w); } int run_command(const char *c) { strcpy(ran, c); return 0; } void spot_command(const char *c, int s) { strcpy(ran, c); } void firefox_open(const char *w) { strcpy(ran, "firefox"); } int firefox_remove(void) { strcpy(ran, "firefox removed"); return 0; }
int trash_put(const char *p, char *id, int n) { strcpy(trashed, p); return 1; } char *read_line(const char *q) { asked++; return answer ? "y" : "n"; } int find_program(const char *n, char *r, int k) { if (strcasecmp(n, "WEATHER")) return 0; strcpy(r, "Weather"); return 1; } int c_programs(int c, char **v) { return 0; } void capture(char **t, size_t *n) { if (t) *t = 0; } u64 ticks_ms(void) { return clock_ += 3000; }
int t_printf(const char *f, ...) { return 0; } void klog(const char *f, ...) {} int stricmp(const char *a, const char *b) { return strcasecmp(a, b); } int strnicmp(const char *a, const char *b, size_t n) { return strncasecmp(a, b, n); }
static void is(const char *w, int ok) { total++; bad += !ok; fprintf(stderr, "  %s  %s\n", ok ? "ok  " : "FAIL", w); }
static int there(const char *id, const char *name, const char *kind) { const char *a, *b, *c; int i, r; for (i = 0; apps_at(i, &a, &b, &c, &r); i++) if (!strcmp(a, id)) return !strcmp(b, name) && !strcmp(c, kind); return 0; }
int main(int c, char **v) {
    strcpy(root, v[1]); is("nobody has looked yet: Steam and Discord are there", there("steam", "Steam", "program") && there("discord", "Discord", "program") && !there("firefox", "Firefox", "program") && !apps_known());
    is("seven are found", apps_scan() == 7); is("a game here", there("game:11", "Small \"Game\"", "game")); is("one on another drive", there("game:526870", "Satisfactory", "game away")); is("the same game twice is there once, as ours", there("game:12", "Both", "game"));
    is("Proton, the runtimes and what is not installed are left out", !there("game:1493710", "Proton Experimental", "game away") && !there("game:13", "Gone", "game away")); is("an AppImage", there("file:/home/downloads/Tool.AppImage", "Tool", "linux program")); is("a program of its own", there("file:/home/apps/x/run", "run", "linux program")); is("no library, no text, nothing for Windows", !there("file:/home/apps/x/lib.so.1", "lib.so.1", "linux program") && !there("file:/home/downloads/setup.exe", "setup.exe", "linux program"));
    read_ = 0; is("the list is kept", there("game:526870", "Satisfactory", "game away") && apps_known());
    apps_start("Satisfactory"); is("a game is started by Steam", !strcmp(played, "steam://rungameid/526870")); apps_start("discord"); is("Discord", !strcmp(ran, "discord")); apps_start("file:/home/downloads/Tool.AppImage"); is("the AppImage", !strcmp(ran, "lx \"/home/downloads/Tool.AppImage\" --appimage-extract-and-run"));
    *ran = *trashed = *played = 0; answer = 0; apps_remove("discord", 0); apps_remove("Tool", 0); apps_remove("own:weather", 0); is("each asks, and without a yes nothing goes", asked == 3 && !*ran && !*trashed);
    apps_remove("game:526870", 1); is("a game on another drive stays, even with a yes", !*ran && !*trashed && !*played); on_[2] = 1; apps_remove("discord", 1); is("what runs stays", !*ran); on_[2] = 0; apps_remove("discord", 1); is("with a yes Discord goes", !strcmp(ran, "discord remove") && !sure_);
    apps_remove("game:11", 1); is("a game of ours: Steam does it", !strcmp(played, "steam://uninstall/11")); apps_remove("Tool", 1); is("the AppImage goes to the trash", !strcmp(trashed, "/home/downloads/Tool.AppImage")); apps_remove("own:weather", 1); is("and a program of one's own", !strcmp(trashed, "/home/programs/Weather"));
    unlink(at("/home/downloads/Tool.AppImage")); is("what was deleted is not listed", !there("file:/home/downloads/Tool.AppImage", "Tool", "linux program")); fprintf(stderr, "%d of %d right\n", total - bad, total); return bad != 0;
}
