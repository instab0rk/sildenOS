/* Runs a Wren program from /home/programs on this PC: the real Wren and silden.wren, the screen as text, files in a folder, and a network where nobody
 * answers. Used by network_tool.sh:  network_tool <folder of the program> <test.wren> <folder for /home> */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <dirent.h>
#include <sys/stat.h>
#include "wren.h"
#define W 154
#define H 46
static char *prog, *home, grid[H][W][8]; static long long t0; static int errors;
static const char *str(WrenVM *vm, int i) { return wrenGetSlotType(vm, i) == WREN_TYPE_STRING ? wrenGetSlotString(vm, i) : ""; }
static int num(WrenVM *vm, int i) { return wrenGetSlotType(vm, i) == WREN_TYPE_NUM ? (int)wrenGetSlotDouble(vm, i) : 0; }
static long long now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000LL + t.tv_nsec / 1000000; }
static char *slurp(const char *p, long *n) { FILE *f = fopen(p, "rb"); char *b; if (!f) return 0; fseek(f, 0, 2); *n = ftell(f); rewind(f); b = malloc(*n + 1); if (fread(b, 1, *n, f) != (size_t)*n) *n = 0; b[*n] = 0; fclose(f); return b; }
static char *where(const char *p) { static char b[4][1000]; static int k; char *o = b[k++ & 3]; if (!strncmp(p, "/home/", 6)) snprintf(o, 1000, "%s/%s", home, p + 6); else snprintf(o, 1000, "%s", p); return o; }
/* where the program may draw: its view and its panel; pane: the part that scrolls, one line more above and below it is not seen */
static int area[8], pane[5]; static int within(const int *r, int x, int y) { return x >= r[0] && x < r[0] + r[2] && y >= r[1] && y < r[1] + r[3]; }
static const char *put(int x, int y, const char *s) { int n = (*s & 0x80) == 0 ? 1 : (*s & 0xE0) == 0xC0 ? 2 : (*s & 0xF0) == 0xE0 ? 3 : 4, i; if (pane[4] && x >= pane[0] && x < pane[0] + pane[2] && (y == pane[1] - 1 || y == pane[1] + pane[3])) { for (i = 0; i < n && *s; i++) s++; return s; }
    if (x >= 0 && x < W && y >= 0 && y < H && (within(area, x, y) || within(area + 4, x, y))) { for (i = 0; i < n && s[i]; i++) grid[y][x][i] = s[i]; grid[y][x][i] = 0; } else if (*s != ' ') printf("OUTSIDE %d,%d: %.20s\n", x, y, s), errors++; for (i = 0; i < n && *s; i++) s++; return s; }
static void f_text(WrenVM *vm) { int x = num(vm, 1), y = num(vm, 2); const char *s = str(vm, 5); if (wrenGetSlotType(vm, 5) != WREN_TYPE_STRING) printf("Screen.text without text\n"), errors++; while (*s) if (*s == 1) s += 2; else s = put(x++, y, s); wrenSetSlotDouble(vm, 0, x); }
static void f_put(WrenVM *vm) { put(num(vm, 1), num(vm, 2), str(vm, 3)); }
static void f_fill(WrenVM *vm) { int x, y; for (y = 0; y < num(vm, 4); y++) for (x = 0; x < num(vm, 3); x++) put(num(vm, 1) + x, num(vm, 2) + y, str(vm, 5)); }
static void f_box(WrenVM *vm) { int x = num(vm, 1), y = num(vm, 2), w = num(vm, 3), h = num(vm, 4), i; const char *s = str(vm, 7); for (i = 0; i < w; i++) put(x + i, y, "-"), put(x + i, y + h - 1, "-"); for (i = 1; i < h - 1; i++) put(x, y + i, "|"), put(x + w - 1, y + i, "|"); for (i = 3; *s; i++) s = put(x + i, y, s); }
static void f_area(WrenVM *vm) { int i; for (i = 0; i < 8; i++) area[i] = num(vm, 1 + i); memset(grid, 0, sizeof grid); }
static void f_sbegin(WrenVM *vm) { int i; if (pane[4]) printf("scrollBegin twice\n"), errors++; for (i = 0; i < 4; i++) pane[i] = num(vm, 1 + i); pane[4] = 1; if (pane[2] < 1 || pane[3] < 1) printf("nothing to scroll in\n"), errors++; }
static void f_send(WrenVM *vm) { pane[4] = 0; }
static void f_ticks(WrenVM *vm) { wrenSetSlotDouble(vm, 0, (double)(now() - t0 + 100000)); }
static void nums(WrenVM *vm, const double *v, int n) { int i; wrenEnsureSlots(vm, 2); wrenSetSlotNewList(vm, 0); for (i = 0; i < n; i++) wrenSetSlotDouble(vm, 1, v[i]), wrenInsertInList(vm, 0, -1, 1); }
static void f_panel(WrenVM *vm) { double v[4]; int i; for (i = 0; i < 4; i++) v[i] = area[4 + i]; if (area[6]) nums(vm, v, 4); else wrenSetSlotNull(vm, 0); } static void f_three(WrenVM *vm) { wrenSetSlotDouble(vm, 0, 3); }
static void f_clock(WrenVM *vm) { time_t t = time(0); struct tm *m = localtime(&t); double v[6] = { m->tm_year + 1900, m->tm_mon + 1, m->tm_mday, m->tm_hour, m->tm_min, m->tm_sec }; nums(vm, v, 6); }
static void f_status(WrenVM *vm) { printf("STATUS %s\n", str(vm, 2)); }
static void f_true(WrenVM *vm) { wrenSetSlotBool(vm, 0, 1); } static void f_false(WrenVM *vm) { wrenSetSlotBool(vm, 0, 0); } static void f_null(WrenVM *vm) { wrenSetSlotNull(vm, 0); }
static void f_on(WrenVM *vm) { wrenSetSlotString(vm, 0, "on"); } static void f_folder(WrenVM *vm) { wrenSetSlotString(vm, 0, "/home/programs/NETWORK_TOOL"); }
static void f_random(WrenVM *vm) { wrenSetSlotDouble(vm, 0, rand() & 0xffff); } static void f_list0(WrenVM *vm) { wrenSetSlotNewList(vm, 0); }
static void f_info(WrenVM *vm) { static const char *const v[] = { "192.168.1.50", "255.255.255.0", "192.168.1.1", "192.168.1.1", "3C:9C:0F:12:34:56", "test", "cable" }; int i; wrenEnsureSlots(vm, 2); wrenSetSlotNewList(vm, 0); wrenSetSlotDouble(vm, 1, 2); wrenInsertInList(vm, 0, -1, 1); for (i = 0; i < 7; i++) wrenSetSlotString(vm, 1, v[i]), wrenInsertInList(vm, 0, -1, 1); for (i = 0; i < 2; i++) wrenSetSlotDouble(vm, 1, 1000), wrenInsertInList(vm, 0, -1, 1); }
static void f_read(WrenVM *vm) { const char *p = str(vm, 1); long n; char *b, q[1000]; if (strstr(p, "/Lists/")) snprintf(q, 1000, "%s%s", prog, strstr(p, "/Lists/")); else snprintf(q, 1000, "%s", where(p)); b = slurp(q, &n); if (b) wrenSetSlotBytes(vm, 0, b, n), free(b); else wrenSetSlotNull(vm, 0); }
static void f_write(WrenVM *vm) { int n; const char *d = wrenGetSlotBytes(vm, 2, &n); FILE *f = fopen(where(str(vm, 1)), "wb"); if (f) fwrite(d, 1, n, f), fclose(f); wrenSetSlotBool(vm, 0, f != 0); }
static void f_named(WrenVM *vm) { const char *p = str(vm, 1); unsigned long h = 5381; char o[20]; while (*p) h = h * 33 + (unsigned char)*p++; sprintf(o, "%016lx", h); wrenSetSlotString(vm, 0, o); }      /* here nothing is encrypted: that is src/kernel/vault.c, tested by tests/vm/programs.py */
static void f_mkdir(WrenVM *vm) { char b[1000], *p; snprintf(b, 1000, "%s", where(str(vm, 1))); for (p = b + 1; *p; p++) if (*p == '/') *p = 0, mkdir(b, 0755), *p = '/'; mkdir(b, 0755); wrenSetSlotBool(vm, 0, 1); }
static void f_list(WrenVM *vm) { DIR *d = opendir(where(str(vm, 1))); struct dirent *e; wrenEnsureSlots(vm, 3); if (!d) { wrenSetSlotNull(vm, 0); return; } wrenSetSlotNewList(vm, 0); while ((e = readdir(d))) if (e->d_name[0] != '.') { wrenSetSlotNewList(vm, 1); wrenSetSlotString(vm, 2, e->d_name); wrenInsertInList(vm, 1, -1, 2); wrenSetSlotDouble(vm, 2, 1); wrenInsertInList(vm, 1, -1, 2); wrenSetSlotBool(vm, 2, e->d_type == DT_DIR); wrenInsertInList(vm, 1, -1, 2); wrenSetSlotString(vm, 2, ""); wrenInsertInList(vm, 1, -1, 2); wrenInsertInList(vm, 0, -1, 1); } closedir(d); }
static void f_shown(WrenVM *vm) { static char b[H * (W * 4 + 1) + 1]; char *p = b, *e; int x, y; for (y = 0; y < H; y++) { e = p; for (x = 0; x < W; x++) { strcpy(p, grid[y][x][0] ? grid[y][x] : " "); if (*p != ' ') e = p + strlen(p); p += strlen(p); } p = e; *p++ = '\n'; } *p = 0; wrenSetSlotString(vm, 0, b); }
static void f_wait(WrenVM *vm) { t0 -= num(vm, 1); }
static WrenForeignMethodFn method(WrenVM *vm, const char *module, const char *cls, int is_static, const char *sig) {
    static const struct { const char *name; WrenForeignMethodFn fn; } t[] = { { "Screen.text(_,_,_,_,_)", f_text }, { "Screen.put(_,_,_,_,_)", f_put }, { "Screen.fill(_,_,_,_,_,_,_)", f_fill }, { "Screen.box(_,_,_,_,_,_,_)", f_box }, { "Sys.ticks", f_ticks }, { "Sys.scrollLines", f_three }, { "Sys.mouseX", f_three }, { "Sys.mouseY", f_three }, { "Screen.scrollBegin(_,_,_,_,_,_)", f_sbegin }, { "Screen.scrollEnd()", f_send }, { "Screen.panel_", f_panel }, { "Test.area(_,_,_,_,_,_,_,_)", f_area }, { "Sys.clock_", f_clock }, { "Sys.status(_,_)", f_status }, { "Sys.version", f_on }, { "Sys.firewall", f_on }, { "Sys.readonly", f_false }, { "Programs.folder", f_folder }, { "Net.random", f_random }, { "Net.wifi_", f_list0 }, { "Net.info_", f_info }, { "File.read(_)", f_read }, { "File.readSealed(_)", f_read }, { "File.writeSealed(_,_)", f_write }, { "File.sealedName(_)", f_named }, { "File.write(_,_)", f_write }, { "File.makeDir(_)", f_mkdir }, { "File.list_(_)", f_list }, { "Test.shown", f_shown }, { "Test.wait(_)", f_wait }, { 0, 0 } };
    char n[200]; int i; snprintf(n, 200, "%s.%s", cls, sig); for (i = 0; t[i].name; i++) if (!strcmp(t[i].name, n)) return t[i].fn; return f_null;
}
static void done(WrenVM *vm, const char *name, WrenLoadModuleResult r) { free((char *)r.source); }
static WrenLoadModuleResult load(WrenVM *vm, const char *name) { WrenLoadModuleResult r; char p[1000]; long n; memset(&r, 0, sizeof r); snprintf(p, 1000, strcmp(name, "silden") ? "%s/%s.wren" : "src/kernel/silden.wren", strcmp(name, "silden") ? prog : 0, name); if (!strcmp(name, "silden")) strcpy(p, "src/kernel/silden.wren"); r.source = slurp(p, &n); r.onComplete = done; return r; }
static void say(WrenVM *vm, const char *s) { fputs(s, stdout); }
static void bad(WrenVM *vm, WrenErrorType t, const char *m, int line, const char *msg) { if (t == WREN_ERROR_STACK_TRACE) printf("   at %s:%d %s\n", m, line, msg); else printf("ERROR %s:%d %s\n", m ? m : "", line, msg); errors++; }
int main(int n, char **v) {
    WrenConfiguration c; WrenVM *vm; char *s; long k; int r; prog = v[1]; home = v[3]; t0 = now(); srand(1); setvbuf(stdout, 0, _IONBF, 0);
    wrenInitConfiguration(&c); c.bindForeignMethodFn = method; c.loadModuleFn = load; c.writeFn = say; c.errorFn = bad; vm = wrenNewVM(&c); s = slurp(v[2], &k); r = wrenInterpret(vm, "main", s); wrenFreeVM(vm); return r != WREN_RESULT_SUCCESS || errors;
}
