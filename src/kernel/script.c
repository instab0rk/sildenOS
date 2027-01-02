/* Wren in sildenOS. Every .wren file in /src/live (and /src/config/themes.wren) runs in its own small virtual
 * machine, so saving one file replaces just that part. The API that Wren code sees is the "silden" module below. */
#include "kernel.h"
#include "../vendor/wren/wren.h"
struct ObjClosure *wrenCompileSource(WrenVM *vm, const char *module, const char *source, bool isExpression, bool printErrors);
extern int *nobreak, last_was_break; int utf8_next(const char **s);
void net_api(WrenVM *vm, const char *sig, WrenForeignMethodFn *out); void net_forget(void *owner); static void timers_drop(void *m);
void html_api(WrenVM *vm, const char *sig, WrenForeignMethodFn *out);
void session_set(const char *k, const char *v); const char *session_get(const char *k); void session_on_sleep(void *owner, void (*fn)(void *), void *arg);
void theme_clear(void); void theme_add(const char *name, int scan, const u32 *c);

typedef struct WMod { char path[256]; WrenVM *vm; WrenHandle *host, *h_draw, *h_key, *h_call, *h_chrome; struct WMod *next; int dead, busy, id, load, quit; u64 used, seen; } WMod;
typedef struct { WMod *m; WrenHandle *obj; } Ref;              /* a tab, command or interface object living in a module */
static WMod *wmods; static Ref *chrome_ref; static char **run_args; static int run_argc;
void *cmd_ctx;                                                 /* set by the shell before it calls a command */

/* whose time it is on the main core, without what is spent waiting; the one that was called last pays */
static WMod *payer; static u64 paid_at, paid_idle; static int wserial = 2;
static WMod *pay(WMod *m) { WMod *was = payer; u64 t, i; if (thread_id()) return 0; t = rdtsc_(); i = idle_cycles(); if (was && t - paid_at > i - paid_idle) was->used += t - paid_at - (i - paid_idle); payer = m; paid_at = t; paid_idle = i; return was; }

/* The Wren side of the API is kernel/silden.wren, read from the snapshot that is running. */

/* ---- helpers ---- */
#define NUM(i) ((int)wrenGetSlotDouble(vm, i))
#define STR(i) (wrenGetSlotType(vm, i) == WREN_TYPE_STRING ? wrenGetSlotString(vm, i) : "")
static WMod *me(WrenVM *vm) { return wrenGetUserData(vm); }
static void ret_num(WrenVM *vm, double d) { wrenSetSlotDouble(vm, 0, d); }
static void ret_str(WrenVM *vm, const char *s) { wrenSetSlotString(vm, 0, s ? s : ""); }
static void y_lines(WrenVM *vm) { ret_num(vm, sys.lines); }
static void y_busy(WrenVM *vm) { ret_num(vm, sys.busy); }
static void ret_bool(WrenVM *vm, int b) { wrenSetSlotBool(vm, 0, b != 0); }
static void ret_list_str(WrenVM *vm, const char **s, int n) { int i; wrenEnsureSlots(vm, 2); wrenSetSlotNewList(vm, 0); for (i = 0; i < n; i++) { wrenSetSlotString(vm, 1, s[i]); wrenInsertInList(vm, 0, -1, 1); } }
static int ch_of(WrenVM *vm, int slot) { const char *s; if (wrenGetSlotType(vm, slot) == WREN_TYPE_NUM) return NUM(slot); s = STR(slot); return *s ? utf8_next(&s) : ' '; }

/* Screen */
static void s_cols(WrenVM *vm) { ret_num(vm, sys.cols); } static void s_rows(WrenVM *vm) { ret_num(vm, sys.rows); }
static void s_width(WrenVM *vm) { ret_num(vm, sys.xres); } static void s_height(WrenVM *vm) { ret_num(vm, sys.yres); }
static void s_pic(WrenVM *vm) { const char *s = pic_show(rect(NUM(1), NUM(2), NUM(3), NUM(4)), STR(5), STR(6)); if (s) ret_str(vm, s); else wrenSetSlotNull(vm, 0); }
static void s_ispic(WrenVM *vm) { ret_bool(vm, is_picture(STR(1))); }
int linux_app(int k), linux_icon(int k, int x, int y); static const char *const apps_[] = { "firefox", "steam", "discord" };
static void s_icon(WrenVM *vm) { const char *n = STR(3); int k; for (k = 2; k >= 0 && strcmp(n, apps_[k]); k--); wrenSetSlotBool(vm, 0, k >= 0 && linux_icon(k, NUM(1), NUM(2))); }
static void y_apps(WrenVM *vm) { int k, s; wrenEnsureSlots(vm, 3); wrenSetSlotNewList(vm, 0); for (k = 0; k < 3; k++) if ((s = linux_app(k))) { wrenSetSlotNewList(vm, 1); wrenSetSlotString(vm, 2, apps_[k]); wrenInsertInList(vm, 1, -1, 2); wrenSetSlotBool(vm, 2, s == 2); wrenInsertInList(vm, 1, -1, 2); wrenInsertInList(vm, 0, -1, 1); } }
static void s_put(WrenVM *vm) { put(NUM(1), NUM(2), ch_of(vm, 3), NUM(4), NUM(5)); }
static void s_text(WrenVM *vm) {
    const char *s = STR(5); int x = NUM(1), y = NUM(2), fg = NUM(3), bg = NUM(4), c;
    while (*s) { c = utf8_next(&s); if (c == 1 && *s) { fg = *s++ - 'a'; continue; } put(x++, y, c, fg, bg); }
    ret_num(vm, x);
}
static void s_fill(WrenVM *vm) { fill(rect(NUM(1), NUM(2), NUM(3), NUM(4)), ch_of(vm, 5), NUM(6), NUM(7)); }
static void s_sbegin(WrenVM *vm) { int h = NUM(4), n = NUM(6); scroll_begin(rect(NUM(1), NUM(2), NUM(3), h), NUM(5), 0, n > h ? n - h : 0); } static void s_send(WrenVM *vm) { scroll_end(); }
static void s_box(WrenVM *vm) { box(rect(NUM(1), NUM(2), NUM(3), NUM(4)), NUM(5), NUM(6), wrenGetSlotType(vm, 7) == WREN_TYPE_STRING ? STR(7) : 0); }
static void s_flush(WrenVM *vm) { flush(); } static int want_redraw; static WMod *calling;
static void s_redraw(WrenVM *vm) { redraw(); }
static void s_pixels(WrenVM *vm) {
    int w = NUM(3), h = NUM(4), n, i; u32 *p;
    if (w <= 0 || h <= 0 || w * h > 4 << 20) return;
    n = wrenGetListCount(vm, 5); p = malloc(w * h * 4); wrenEnsureSlots(vm, 7);
    for (i = 0; i < w * h; i++) { if (i < n) { wrenGetListElement(vm, 5, i, 6); p[i] = (u32)wrenGetSlotDouble(vm, 6); } else p[i] = 0; }
    blit(NUM(1), NUM(2), w, h, p); free(p);
}
int pointer_glide(int line); static void s_sto(WrenVM *vm) { ret_bool(vm, pointer_glide(NUM(1))); }
static void s_panel(WrenVM *vm) {                                 /* right of the view, for a tab that asked for it */
    int x = sys.view.x + sys.view.w + 1, w = (tiles_count() > 1 ? tile_now.x + tile_now.w : sys.cols) - x, v[4], i; Tab *t = &sys.tabs[sys.tab]; if (!t->panel || t->owner != me(vm) || w < 20) { wrenSetSlotNull(vm, 0); return; }
    v[0] = x; v[1] = sys.view.y - 1; v[2] = w; v[3] = sys.view.h + 2; wrenEnsureSlots(vm, 2); wrenSetSlotNewList(vm, 0); for (i = 0; i < 4; i++) { wrenSetSlotDouble(vm, 1, v[i]); wrenInsertInList(vm, 0, -1, 1); }
}
static void s_view(WrenVM *vm) { int v[4], i; v[0] = sys.view.x; v[1] = sys.view.y; v[2] = sys.view.w; v[3] = sys.view.h; wrenEnsureSlots(vm, 2); wrenSetSlotNewList(vm, 0); for (i = 0; i < 4; i++) { wrenSetSlotDouble(vm, 1, v[i]); wrenInsertInList(vm, 0, -1, 1); } }
static void s_setview(WrenVM *vm) { sys.view = rect(NUM(1), NUM(2), NUM(3), NUM(4)); }
static void y_bat(WrenVM *vm) {                                  /* [percent, charging, on mains, low, minutes] or null */
    int f, m, p = battery(&f, &m), i, v[5]; v[0] = p; v[1] = f & 1; v[2] = (f & 2) != 0; v[3] = (f & 8) != 0; v[4] = m;
    if (p < 0) { wrenSetSlotNull(vm, 0); return; }
    wrenEnsureSlots(vm, 2); wrenSetSlotNewList(vm, 0); for (i = 0; i < 5; i++) { if (i == 1 || i == 2 || i == 3) wrenSetSlotBool(vm, 1, v[i]); else wrenSetSlotDouble(vm, 1, v[i]); wrenInsertInList(vm, 0, -1, 1); }
}
int mic_state(void); int share_state(void), share_screen(void); static void y_sharing(WrenVM *vm) { ret_num(vm, share_state() == 3 ? share_screen() + 1 : 0); }
static void y_listens(WrenVM *vm) { ret_num(vm, mic_state()); }
int testlink_state(void); static void y_testlink(WrenVM *vm) { ret_num(vm, testlink_state()); }
static void y_bluetooth(WrenVM *vm) { ret_num(vm, sys.safemode || sys.installer ? -1 : bt_state()); }
int claude_state(const char **w, const char **more, const char **at, int *on, int *secs);
static void y_claude(WrenVM *vm) { const char *t[3]; int on, secs, i, s = claude_state(t, t + 1, t + 2, &on, &secs); wrenEnsureSlots(vm, 2); wrenSetSlotNewList(vm, 0); wrenSetSlotDouble(vm, 1, s); wrenInsertInList(vm, 0, -1, 1); for (i = 0; i < 3; i++) { wrenSetSlotString(vm, 1, t[i]); wrenInsertInList(vm, 0, -1, 1); } wrenSetSlotBool(vm, 1, on); wrenInsertInList(vm, 0, -1, 1); wrenSetSlotDouble(vm, 1, secs); wrenInsertInList(vm, 0, -1, 1); }
static void y_volume(WrenVM *vm) { int m, v = audio_volume(&m); if (v < 0) wrenSetSlotNull(vm, 0); else ret_num(vm, m ? -1 : v); }
static void y_song(WrenVM *vm) { int a, n, p; const char *s = audio_song(&a, &n, &p); if (!s) { wrenSetSlotNull(vm, 0); return; } wrenEnsureSlots(vm, 2); wrenSetSlotNewList(vm, 0); wrenSetSlotString(vm, 1, s); wrenInsertInList(vm, 0, -1, 1); wrenSetSlotDouble(vm, 1, a); wrenInsertInList(vm, 0, -1, 1); wrenSetSlotDouble(vm, 1, n); wrenInsertInList(vm, 0, -1, 1); wrenSetSlotBool(vm, 1, p); wrenInsertInList(vm, 0, -1, 1); }
static void y_play(WrenVM *vm) { char b[200]; int ok = audio_file(STR(1)); if (ok) snprintf(b, sizeof b, "Playing. In the terminal: play pause, play stop"); else snprintf(b, sizeof b, "Cannot play it: %s", audio_wrong()); wrenSetSlotString(vm, 0, b); }
static void y_temp(WrenVM *vm) { int t = temperature(0); if (t < 0) wrenSetSlotNull(vm, 0); else ret_num(vm, t); }
static void y_fan(WrenVM *vm) { int f; temperature(&f); if (f < 0) wrenSetSlotNull(vm, 0); else ret_num(vm, f); }
static void y_touch(WrenVM *vm) { ret_bool(vm, sys.touch); } static void y_clip(WrenVM *vm) { ret_str(vm, clipboard()); } static void y_copy(WrenVM *vm) { set_clipboard(STR(1)); }
static void y_clipno(WrenVM *vm) { extern u32 clip_count; ret_num(vm, clip_count); } static void y_haspic(WrenVM *vm) { int n; ret_bool(vm, clip_image(&n) != 0); }
static void y_savepic(WrenVM *vm) { int n; const u8 *d = clip_image(&n); ret_bool(vm, d && write_file(STR(1), d, n)); }
static void y_copypic(WrenVM *vm) { size_t n; u8 *d = (u8 *)read_file(STR(1), &n); int ok = d && n < 1 << 28 && is_png(d, (int)n); if (ok) set_clip_image(d, (int)n); else free(d); ret_bool(vm, ok); }
static void y_inst(WrenVM *vm) { ret_bool(vm, sys.installer); }
static void y_mx(WrenVM *vm) { ret_num(vm, sys.mx); } static void y_my(WrenVM *vm) { ret_num(vm, sys.my); } static void y_mouse(WrenVM *vm) { ret_bool(vm, sys.mouse); }
/* Sys */
static void y_version(WrenVM *vm) { ret_str(vm, OS_VERSION); } static void y_snap(WrenVM *vm) { ret_str(vm, sys.snapshot); }
extern char user_name[]; static void y_user(WrenVM *vm) { ret_str(vm, user_name); }
static void y_theme(WrenVM *vm) { ret_str(vm, sys.theme); } static void y_keymap(WrenVM *vm) { ret_str(vm, sys.keymap); }
static void y_cpu(WrenVM *vm) { ret_str(vm, sys.cpu); } static void y_cpus(WrenVM *vm) { ret_num(vm, sys.cpus); }
static void y_usage(WrenVM *vm) { ret_num(vm, cpu_usage()); }
static void y_hist(WrenVM *vm) { u8 h[120]; int n = cpu_history(h, NUM(1)), i; wrenEnsureSlots(vm, 2); wrenSetSlotNewList(vm, 0); for (i = 0; i < n; i++) { wrenSetSlotDouble(vm, 1, h[i]); wrenInsertInList(vm, 0, -1, 1); } }
static void y_memused(WrenVM *vm) { ret_num(vm, (double)mem_used()); } static void y_memtotal(WrenVM *vm) { ret_num(vm, (double)sys.mem_total); }
static void y_disktotal(WrenVM *vm) { ret_num(vm, (double)sys.disk_total); } static void y_diskfree(WrenVM *vm) { ret_num(vm, (double)sys.disk_free); }
static void y_ro(WrenVM *vm) { ret_bool(vm, sys.readonly); } static void y_dirty(WrenVM *vm) { ret_bool(vm, sys.dirty); }
static void y_mods(WrenVM *vm) { ret_num(vm, sys.nmodules); } static void y_ticks(WrenVM *vm) { ret_num(vm, (double)ticks_ms()); } static void y_curs(WrenVM *vm) { wrenSetSlotBool(vm, 0, cursor_shown()); }
static void y_net(WrenVM *vm) { char b[40]; net_status(b, 40); ret_str(vm, b); }
int gpu_facts(char *o, int n, int *v), claude_active(void); static void y_active(WrenVM *vm) { wrenSetSlotDouble(vm, 0, claude_active()); }
static void y_graphics(WrenVM *vm) { char b[80]; int v[4], i; if (!gpu_facts(b, sizeof b, v)) { wrenSetSlotNull(vm, 0); return; } wrenEnsureSlots(vm, 2); wrenSetSlotNewList(vm, 0); wrenSetSlotString(vm, 1, b); wrenInsertInList(vm, 0, -1, 1); for (i = 0; i < 4; i++) wrenSetSlotDouble(vm, 1, v[i]), wrenInsertInList(vm, 0, -1, 1); }
int gpu_bar(char *o, int n); static void y_card(WrenVM *vm) { char b[40]; int c = gpu_bar(b, sizeof b); if (!c) { wrenSetSlotNull(vm, 0); return; } wrenEnsureSlots(vm, 2); wrenSetSlotNewList(vm, 0); wrenSetSlotDouble(vm, 1, c == C_BAD ? 2 : c == C_GW); wrenInsertInList(vm, 0, -1, 1); wrenSetSlotString(vm, 1, b); wrenInsertInList(vm, 0, -1, 1); }
static void y_link(WrenVM *vm) { char b[80]; int p, s = net_link(b, 80, &p); wrenEnsureSlots(vm, 2); wrenSetSlotNewList(vm, 0); wrenSetSlotDouble(vm, 1, s); wrenInsertInList(vm, 0, -1, 1); wrenSetSlotString(vm, 1, b); wrenInsertInList(vm, 0, -1, 1); wrenSetSlotDouble(vm, 1, p); wrenInsertInList(vm, 0, -1, 1); }
static void y_wall(WrenVM *vm) { char b[40]; fw_status(b, 40); ret_str(vm, b); }
static void y_args(WrenVM *vm) { ret_list_str(vm, (const char **)run_args, run_argc); }
static void y_clock(WrenVM *vm) { Clock c = now(); int v[6], i; v[0] = c.year; v[1] = c.month; v[2] = c.day; v[3] = c.hour; v[4] = c.min; v[5] = c.sec; wrenEnsureSlots(vm, 2); wrenSetSlotNewList(vm, 0); for (i = 0; i < 6; i++) { wrenSetSlotDouble(vm, 1, v[i]); wrenInsertInList(vm, 0, -1, 1); } }
static void y_status(WrenVM *vm) { set_status(NUM(1), "%s", STR(2)); }
static void y_notify(WrenVM *vm) { notify(C_TEXT, "", STR(1), "%s", STR(2)); }
static void y_unread(WrenVM *vm) { ret_num(vm, notify_new); }
int status_age(void); static void y_sage(WrenVM *vm) { ret_num(vm, status_age()); } static void y_stext(WrenVM *vm) { ret_str(vm, sys.status); } static void y_scol(WrenVM *vm) { ret_num(vm, sys.status_col); }
static void y_run(WrenVM *vm) { ret_num(vm, run_command(STR(1))); }
static void y_procs(WrenVM *vm); static void y_threads(WrenVM *vm);
static const char *kn[] = { "", "up", "down", "right", "left", "home", "end", "insert", "delete", "pageup", "pagedown", "f1", "f2", "f3", "f4", "f5", "f6", "f7", "f8", "f9", "f10", "f11", "f12", "escape",
    "click", "rightclick", "wheelup", "wheeldown", "doubleclick", "zoomin", "zoomout", "drag", "drop", "hold", "copy", "paste", "search",
    "power", "network", "load", "heat", "battery", "clock", "quick", "bluetooth", "firefox", "steam", "discord", "sharing", "bar", "print", "toast" };
static const char *kname(Key k) {
    if (k.key) return k.key < (int)(sizeof kn / sizeof *kn) ? kn[k.key] : ""; if (k.ch == '\n') return "enter"; if (k.ch == 8) return "backspace"; if (k.ch == 9) return "tab"; return "";
}
static void s_hotspot(WrenVM *vm) {                                /* Screen.hotspot(x, y, w, h, "f2") */
    const char *n = STR(5); int i, k = !strcmp(n, "enter") ? -'\n' : !strcmp(n, "tab") ? -9 : !strcmp(n, "backspace") ? -8 : 0;
    for (i = 1; !k && i < (int)(sizeof kn / sizeof *kn); i++) if (!strcmp(kn[i], n)) k = i;
    if (!k && !strncmp(n, "workspace", 9) && n[9] >= '1' && n[9] <= '9') k = K_SPACE1 + n[9] - '1';
    if (!k && *n && !n[1]) k = -(u8)*n;                              /* a single character */
    if (k) hotspot(rect(NUM(1), NUM(2), NUM(3), NUM(4)), k);
}
static void key_slots(WrenVM *vm, Key k, int at) {                 /* ch, name, ctrl, alt, shift into five slots from at */
    char c[8], *o = c; int ch = k.key || k.ch == '\n' || k.ch == 8 || k.ch == 9 ? 0 : k.ch;
    if (ch < 0x80) { if (ch) *o++ = ch; } else if (ch < 0x800) *o++ = 0xC0 | ch >> 6, *o++ = 0x80 | (ch & 63); else *o++ = 0xE0 | ch >> 12, *o++ = 0x80 | (ch >> 6 & 63), *o++ = 0x80 | (ch & 63);
    *o = 0;
    wrenSetSlotString(vm, at, c); wrenSetSlotString(vm, at + 1, kname(k)); wrenSetSlotBool(vm, at + 2, k.ctrl); wrenSetSlotBool(vm, at + 3, k.alt); wrenSetSlotBool(vm, at + 4, k.shift);
}
static void y_key(WrenVM *vm) {
    Key k = getkey(wrenGetSlotType(vm, 1) == WREN_TYPE_NUM ? NUM(1) : -1); int i;
    if (!k.ch && !k.key) { wrenSetSlotNull(vm, 0); return; }
    wrenEnsureSlots(vm, 7); key_slots(vm, k, 2); wrenSetSlotNewList(vm, 0); for (i = 2; i < 7; i++) wrenInsertInList(vm, 0, -1, i);
}
static void y_sleep(WrenVM *vm) { sleep_ms(NUM(1)); } static void y_intr(WrenVM *vm) { ret_bool(vm, interrupted()); }
int firefox_tab(void); static void y_firefox(WrenVM *vm) { ret_bool(vm, firefox_tab()); }
static void y_tab(WrenVM *vm) { ret_str(vm, sys.tabs[sys.tab].name); }
static void y_tiles(WrenVM *vm) { ret_num(vm, tiles_count()); } static void y_space(WrenVM *vm) { ret_num(vm, tiles_state(NUM(1) - 1)); }
static void y_tabs(WrenVM *vm) { const char *n[28]; int i; for (i = 0; i < sys.ntabs; i++) n[i] = sys.tabs[i].name; ret_list_str(vm, n, sys.ntabs); }
static void y_gotab(WrenVM *vm) { go_tab(STR(1)); } static void y_edit(WrenVM *vm) { ret_bool(vm, open_in_editor(STR(1))); }
static void y_themes(WrenVM *vm) { const char *n[40]; int i, k = theme_count(); for (i = 0; i < k && i < 40; i++) n[i] = theme_name(i); ret_list_str(vm, n, i); }
static void y_settheme(WrenVM *vm) { int ok = set_theme(STR(1)); if (ok) settings_save(); ret_bool(vm, ok); }
static void y_themecolor(WrenVM *vm) { ret_num(vm, theme_rgb(NUM(1))); }
/* Term */
static void t_write(WrenVM *vm) { const char *s = STR(1); con_write(s, strlen(s)); } static void t_clear(WrenVM *vm) { term_clear(); }
/* File */
static void f_read(WrenVM *vm) {
    size_t n; char *t = read_file(STR(1), &n);
    if (!t) { wrenSetSlotNull(vm, 0); return; }
    if (wrenGetSlotCount(vm) > 2 && wrenGetSlotType(vm, 2) == WREN_TYPE_NUM && n > (size_t)NUM(2)) n = NUM(2);
    wrenSetSlotBytes(vm, 0, t, n); free(t);
}
static void f_write(WrenVM *vm) { int n; const char *d = wrenGetSlotType(vm, 2) == WREN_TYPE_STRING ? wrenGetSlotBytes(vm, 2, &n) : (n = 0, ""); ret_bool(vm, write_file(STR(1), d, n)); }
int vault_write(const char *path, const void *d, size_t n); i64 vault_open(char *b, size_t n); int vault_name(const char *name, char *o);
static void f_rsealed(WrenVM *vm) { size_t n; char *t = read_file(STR(1), &n); i64 k = t ? vault_open(t, n) : -1; if (k > 8 && !memcmp(t, "FINGER1", 8)) k = -1; if (k < 0) wrenSetSlotNull(vm, 0); else wrenSetSlotBytes(vm, 0, t, (size_t)k); free(t); }
static void f_wsealed(WrenVM *vm) { int n; const char *d = wrenGetSlotType(vm, 2) == WREN_TYPE_STRING ? wrenGetSlotBytes(vm, 2, &n) : (n = 0, ""); ret_bool(vm, vault_write(STR(1), d, n)); }
static void f_nsealed(WrenVM *vm) { char o[20]; if (vault_name(STR(1), o)) ret_str(vm, o); else wrenSetSlotNull(vm, 0); }
static void f_remove(WrenVM *vm) { ret_bool(vm, remove_path(STR(1))); }
static void f_trash(WrenVM *vm) { char id[40]; if (trash_put(STR(1), id, sizeof id)) ret_str(vm, id); else wrenSetSlotNull(vm, 0); }
static void f_back(WrenVM *vm) { char to[600]; if (trash_back(STR(1), to, sizeof to)) ret_str(vm, to); else wrenSetSlotNull(vm, 0); }
static void f_drop(WrenVM *vm) { int all = !*STR(1); ret_bool(vm, trash_drop(all ? 0 : STR(1))); fs_stat(); }
static void f_bin(WrenVM *vm) {                                   /* [[id, where it was, folder or not], ...], the newest first */
    char id[40], from[512]; int i, dir, n = trash_list(); wrenEnsureSlots(vm, 3); wrenSetSlotNewList(vm, 0);
    for (i = 0; i < n && trash_get(i, id, from, &dir); i++) { wrenSetSlotNewList(vm, 1); wrenSetSlotString(vm, 2, id); wrenInsertInList(vm, 1, -1, 2); wrenSetSlotString(vm, 2, from); wrenInsertInList(vm, 1, -1, 2); wrenSetSlotBool(vm, 2, dir); wrenInsertInList(vm, 1, -1, 2); wrenInsertInList(vm, 0, -1, 1); }
}
 static void f_mkdir(WrenVM *vm) { ret_bool(vm, make_dir(STR(1))); }
static void f_exists(WrenVM *vm) { ret_num(vm, exists(STR(1))); } static void f_copy(WrenVM *vm) { ret_bool(vm, copy_path(STR(1), STR(2))); }
static void f_list(WrenVM *vm) {
    Entry *e; int n = list_dir(STR(1), &e), i; char d[24];
    if (n < 0) { wrenSetSlotNull(vm, 0); return; }
    wrenEnsureSlots(vm, 3); wrenSetSlotNewList(vm, 0);
    for (i = 0; i < n; i++) {
        wrenSetSlotNewList(vm, 1);
        wrenSetSlotString(vm, 2, e[i].name); wrenInsertInList(vm, 1, -1, 2); wrenSetSlotDouble(vm, 2, (double)e[i].size); wrenInsertInList(vm, 1, -1, 2);
        wrenSetSlotBool(vm, 2, e[i].dir); wrenInsertInList(vm, 1, -1, 2);
        snprintf(d, 24, "%04d-%02d-%02d %02d:%02d", e[i].mod.year, e[i].mod.month, e[i].mod.day, e[i].mod.hour, e[i].mod.min); wrenSetSlotString(vm, 2, d); wrenInsertInList(vm, 1, -1, 2);
        wrenInsertInList(vm, 0, -1, 1);
    }
    free(e);
}
/* Web */
int http_fetch_h(const char *url, const char *post, const char *extra, Http *r);
static void w_fetch(WrenVM *vm) {
    char extra[1024] = ""; Http r; int ok, i;
    if (wrenGetSlotCount(vm) > 3 && wrenGetSlotType(vm, 3) == WREN_TYPE_STRING) {          /* extra header lines, \n or \r\n separated */
        const char *h = STR(3); int o = 0; while (*h && o < 1000) { if (*h == '\r') { h++; continue; } if (*h == '\n') { extra[o++] = '\r'; } extra[o++] = *h++; }
        if (o && extra[o - 1] != '\n') { extra[o++] = '\r'; extra[o++] = '\n'; } extra[o] = 0;
    }
    ok = http_fetch_h(STR(1), wrenGetSlotType(vm, 2) == WREN_TYPE_STRING ? STR(2) : 0, extra[0] ? extra : 0, &r);
    wrenEnsureSlots(vm, 3); wrenSetSlotNewList(vm, 0);
    for (i = 0; i < 6; i++) {
        if (i == 0) wrenSetSlotDouble(vm, 1, r.status); else if (i == 1) wrenSetSlotString(vm, 1, r.url); else if (i == 2) wrenSetSlotString(vm, 1, r.type);
        else if (i == 3) wrenSetSlotString(vm, 1, r.error); else if (i == 4) wrenSetSlotBytes(vm, 1, r.data ? r.data : "", r.data ? r.len : 0); else wrenSetSlotBool(vm, 1, ok);
        wrenInsertInList(vm, 0, -1, 1);
    }
    http_free(&r);
}
static void w_join(WrenVM *vm) { char o[1100]; url_join(STR(1), STR(2), o, sizeof o); ret_str(vm, o); }
/* Page: the browser's page (page.c) */
void page_open(const char *url, const char *post); void page_show(const char *url, const char *html, int n, float at, int hist); int page_move(int d); const char *page_past(int d); void page_stop(void); void page_view(Rect r); void page_click(void); int page_key(Key k); void page_next(int d); int page_enter(void); void page_glide(int d); void page_side(int d); int page_find(const char *t, int d); const char *page_info(int what); int page_state(int what); void page_reader(int on); int page_save(const char *f);
static Key lastk;
void page_hand(void); static void p_open(WrenVM *vm) { page_hand(); page_open(STR(1), 0); } static void p_show(WrenVM *vm) { int n = 0; const char *h = wrenGetSlotType(vm, 2) == WREN_TYPE_STRING ? wrenGetSlotBytes(vm, 2, &n) : ""; page_show(STR(1), h, n, (float)wrenGetSlotDouble(vm, 3), wrenGetSlotBool(vm, 4)); }
static void p_move(WrenVM *vm) { ret_num(vm, page_move(NUM(1))); } static void p_past(WrenVM *vm) { ret_str(vm, page_past(NUM(1))); } static void p_stop(WrenVM *vm) { page_stop(); } static void p_view(WrenVM *vm) { page_view(rect(NUM(1), NUM(2), NUM(3), NUM(4))); }
static void p_click(WrenVM *vm) { page_click(); } static void p_key(WrenVM *vm) { ret_bool(vm, page_key(lastk)); } static void p_next(WrenVM *vm) { page_next(NUM(1)); } static void p_enter(WrenVM *vm) { ret_bool(vm, page_enter()); }
static void p_glide(WrenVM *vm) { page_glide(NUM(1)); } static void p_side(WrenVM *vm) { page_side(NUM(1)); } static void p_find(WrenVM *vm) { ret_bool(vm, page_find(STR(1), NUM(2))); } static void p_info(WrenVM *vm) { ret_str(vm, page_info(NUM(1))); } static void p_state(WrenVM *vm) { ret_num(vm, page_state(NUM(1))); }
int js_switch(int on); static void p_scripts(WrenVM *vm) { js_switch(wrenGetSlotBool(vm, 1)); }
static void p_reader(WrenVM *vm) { page_reader(wrenGetSlotBool(vm, 1)); } static void p_save(WrenVM *vm) { ret_bool(vm, page_save(STR(1))); }
/* Commands, tabs, interface, session, themes: these keep references into the module */
static Ref *ref(WrenVM *vm, int slot) { Ref *r = calloc(1, sizeof *r); r->m = me(vm); r->obj = wrenGetSlotHandle(vm, slot); return r; }
static int call_cmd(int argc, char **argv);
/* for windows.c and settings.c */
int windows_api(WrenVM *vm, const char *cls, const char *sig, WrenForeignMethodFn *out);
void *wren_keep(WrenVM *vm, int slot) { return ref(vm, slot); } void wren_let(void *r) { Ref *x = r; if (x) { if (!x->m->dead) wrenReleaseHandle(x->m->vm, x->obj); free(x); } } void *wren_owner(void *r) { return ((Ref *)r)->m; } int wren_calling(void) { return calling != 0; } int wren_busy(void *r) { return ((Ref *)r)->m->busy; }
static void tb_system(WrenVM *vm) { system_set(ref(vm, 1)); } static void s_later(WrenVM *vm) { want_redraw = 1; } static void y_log(WrenVM *vm) { klog("%s\n", STR(1)); } static void y_openfile(WrenVM *vm) { char c[600]; snprintf(c, sizeof c, "open \"%s\"", STR(1)); run_command(c); }
static void y_dragx(WrenVM *vm) { ret_num(vm, sys.sx); } static void y_dragy(WrenVM *vm) { ret_num(vm, sys.sy); } static void y_fh(WrenVM *vm) { ret_num(vm, sys.fh); } static void y_firmware(WrenVM *vm) { ret_str(vm, sys.firmware); } static void y_safe(WrenVM *vm) { ret_bool(vm, sys.safemode); }
static void y_unsaved(WrenVM *vm) { ret_bool(vm, ed_modified()); } void firefox_open(const char *what); static void y_ffopen(WrenVM *vm) { firefox_open(0); } static void y_term(WrenVM *vm) { go_tab("TERMINAL"); term_new(); }
static void c_has(WrenVM *vm) { int i; for (i = 0; i < ncmds && strcmp(cmds[i].name, STR(1)); i++); ret_bool(vm, i < ncmds); }
int program_names(char names[][64], int max, int running); static void pg_names(WrenVM *vm) { static char b[60][64]; const char *n[60]; int i, k = program_names(b, 60, 0); for (i = 0; i < k; i++) n[i] = b[i]; ret_list_str(vm, n, k); }
static void x_lower(WrenVM *vm) { char *t = strdup(STR(1)); u8 *p; for (p = (u8 *)t; *p; p++) if (*p >= 'A' && *p <= 'Z') *p += 32; else if (*p == 0xC3 && p[1] >= 0x80 && p[1] <= 0x9E && p[1] != 0x97) *++p += 32; ret_str(vm, t); free(t); }
int theme_get(const char *n, u32 *c); void themes_keep(void); extern void (*load_step)(int i, int n, const char *name);
static void th_get(WrenVM *vm) { u32 c[C_COUNT]; int i, k = theme_get(STR(1), c); if (k < 0) { wrenSetSlotNull(vm, 0); return; } wrenEnsureSlots(vm, 4); wrenSetSlotNewList(vm, 0); wrenSetSlotNewList(vm, 1); for (i = 0; i < C_COUNT; i++) { wrenSetSlotDouble(vm, 2, c[i]); wrenInsertInList(vm, 1, -1, 2); } wrenInsertInList(vm, 0, -1, 1); wrenSetSlotDouble(vm, 1, k); wrenInsertInList(vm, 0, -1, 1); }
static void th_add(WrenVM *vm); static void th_set(WrenVM *vm) { th_add(vm); themes_keep(); }
static void f_changes(WrenVM *vm) { ret_num(vm, file_changes(STR(1))); } static void y_booting(WrenVM *vm) { ret_bool(vm, load_step != 0); }
static void ks_clear(WrenVM *vm) { keys_clear(); } static void ks_set(WrenVM *vm) { const char *s = keys_set(NUM(1), STR(2), STR(3)); if (s) ret_str(vm, s); else wrenSetSlotNull(vm, 0); } static void ks_run(WrenVM *vm) { ret_bool(vm, keys_run(NUM(1), STR(2), STR(3))); }
static void ks_list(WrenVM *vm) { int s = NUM(1), i, j; const char *t[4]; char now[200]; wrenEnsureSlots(vm, 4); wrenSetSlotNewList(vm, 0); for (i = 0; keys_at(s, i, &t[0], &t[1], &t[3], now); i++) { t[2] = now; wrenSetSlotNewList(vm, 1); for (j = 0; j < 4; j++) { wrenSetSlotString(vm, 2, t[j]); wrenInsertInList(vm, 1, -1, 2); } wrenInsertInList(vm, 0, -1, 1); } }
static void ks_of(WrenVM *vm) { int i; const char *a, *b, *c; char now[200], *p; for (i = 0; keys_at(0, i, &a, &b, &c, now); i++) if (!strcmp(a, STR(1))) { if ((p = strchr(now, ','))) *p = 0; ret_str(vm, now); return; } ret_str(vm, "none"); }
static void c_add(WrenVM *vm) { void *o = cur_owner; cur_owner = me(vm); add_command(strdup(STR(1)), strdup(STR(2)), call_cmd); cmds[ncmds - 1].ctx = ref(vm, 3); cur_owner = o; }
static void tab_draw(Rect v); static int tab_keyfn(Key k); static void ui_draw(void);
static void tb_add(WrenVM *vm) { void *o = cur_owner; int i; cur_owner = me(vm); add_tab(STR(1), tab_draw, tab_keyfn); for (i = 0; i < sys.ntabs; i++) if (!strcmp(sys.tabs[i].name, STR(1)) && sys.tabs[i].owner == me(vm)) sys.tabs[i].ctx = ref(vm, 2), sys.tabs[i].panel = 0; cur_owner = o; }
static void tb_add3(WrenVM *vm) { int i; tb_add(vm); for (i = 0; i < sys.ntabs; i++) if (!strcmp(sys.tabs[i].name, STR(1)) && sys.tabs[i].owner == me(vm)) sys.tabs[i].panel = NUM(3); }
static void tb_panel(WrenVM *vm) { ret_num(vm, sys.tabs[sys.tab].panel); }
static void ui_set(WrenVM *vm) { chrome_ref = ref(vm, 1); sys.chrome = ui_draw; }
static void se_get(WrenVM *vm) { const char *v = session_get(STR(1)); if (v) ret_str(vm, v); else wrenSetSlotNull(vm, 0); }
static void se_set(WrenVM *vm) { session_set(STR(1), STR(2)); }
static void run_sleep(void *a);
static void se_sleep(WrenVM *vm) { session_on_sleep(me(vm), run_sleep, ref(vm, 1)); }
static void tm_once(WrenVM *vm); static void tm_add(WrenVM *vm); static void tm_add0(WrenVM *vm) { tm_add(vm); }
static void pg_folder(WrenVM *vm) { char p[256], *e; strcpy(p, me(vm)->path); if ((e = strrchr(p, '/'))) *e = 0; ret_str(vm, p); }
#define PROGS "/home/programs/"
/* the files in built-in are no programs with a folder of their own: each adds a command, like a live file (shell.c) */
int is_builtin(const char *p) { return !strnicmp(p, PROGS "built-in/", strlen(PROGS "built-in/")); }
static int in_program(const char *p) { return !strnicmp(p, PROGS, strlen(PROGS)) && !is_builtin(p); }
int apps_at(int i, const char **id, const char **name, const char **kind, int *runs), apps_scan(void), apps_known(void), apps_start(const char *n), apps_remove(const char *n, int yes); static void pg_known(WrenVM *vm) { wrenSetSlotBool(vm, 0, apps_known()); } static void pg_scan(WrenVM *vm) { ret_num(vm, apps_scan()); }
static void pg_apps(WrenVM *vm) { const char *t[3]; int i, k, on; wrenEnsureSlots(vm, 3); wrenSetSlotNewList(vm, 0); for (i = 0; apps_at(i, &t[0], &t[1], &t[2], &on); i++) { wrenSetSlotNewList(vm, 1); for (k = 0; k < 3; k++) wrenSetSlotString(vm, 2, t[k]), wrenInsertInList(vm, 1, -1, 2); wrenSetSlotBool(vm, 2, on); wrenInsertInList(vm, 1, -1, 2); wrenInsertInList(vm, 0, -1, 1); } }
static void pg_running(WrenVM *vm) { WMod *m; const char *n[40]; static char b[40][64]; int k = 0; for (m = wmods; m && k < 40; m = m->next) if (in_program(m->path)) { char *e; snprintf(b[k], 64, "%s", m->path + 15); if ((e = strchr(b[k], '/'))) *e = 0; n[k] = b[k]; k++; } ret_list_str(vm, n, k); }
static void th_clear(WrenVM *vm) { theme_clear(); }
static void th_add(WrenVM *vm) { u32 c[C_COUNT]; int i; wrenEnsureSlots(vm, 5); for (i = 0; i < C_COUNT; i++) { wrenGetListElement(vm, 3, i, 4); c[i] = wrenGetSlotType(vm, 4) == WREN_TYPE_NUM ? (u32)wrenGetSlotDouble(vm, 4) : 0; } theme_add(STR(1), NUM(2), c); }

static void k_cores(WrenVM *vm); static void k_start(WrenVM *vm); static void k_done(WrenVM *vm); static void k_result(WrenVM *vm); static void k_stop(WrenVM *vm);
static const struct { const char *cls, *sig; WrenForeignMethodFn fn; } binds[] = {
    { "Screen", "cols", s_cols }, { "Screen", "rows", s_rows }, { "Screen", "width", s_width }, { "Screen", "height", s_height },
    { "Screen", "put(_,_,_,_,_)", s_put }, { "Screen", "picture(_,_,_,_,_,_)", s_pic }, { "Screen", "isPicture(_)", s_ispic }, { "Screen", "scrollBegin(_,_,_,_,_,_)", s_sbegin }, { "Screen", "scrollEnd()", s_send }, { "Screen", "scrollTo(_)", s_sto }, { "Screen", "panel_", s_panel }, { "Screen", "text(_,_,_,_,_)", s_text }, { "Screen", "fill(_,_,_,_,_,_,_)", s_fill }, { "Screen", "box(_,_,_,_,_,_,_)", s_box },
    { "Screen", "flush()", s_flush }, { "Screen", "redraw()", s_redraw }, { "Screen", "pixels(_,_,_,_,_)", s_pixels }, { "Screen", "view_", s_view }, { "Screen", "setView_(_,_,_,_)", s_setview }, { "Screen", "hotspot(_,_,_,_,_)", s_hotspot },
    { "Sys", "firefoxTab", y_firefox }, { "Sys", "version", y_version }, { "Sys", "snapshot", y_snap }, { "Sys", "user", y_user }, { "Sys", "theme", y_theme }, { "Sys", "keymap", y_keymap }, { "Sys", "cpu", y_cpu }, { "Sys", "cpus", y_cpus }, { "Sys", "cpusBusy", y_busy }, { "Sys", "scrollLines", y_lines }, { "Sys", "touch", y_touch }, { "Sys", "clipboard", y_clip }, { "Sys", "clipNumber", y_clipno }, { "Sys", "hasPicture", y_haspic }, { "Sys", "savePicture(_)", y_savepic }, { "Sys", "copyPicture(_)", y_copypic }, { "Sys", "copy(_)", y_copy }, { "Sys", "cores", k_cores },
    { "Task", "start_(_,_)", k_start }, { "Task", "done_(_)", k_done }, { "Task", "result_(_)", k_result }, { "Task", "stop_(_)", k_stop },
    { "Sys", "cpuUsage", y_usage }, { "Sys", "cpuHistory(_)", y_hist }, { "Sys", "memUsed", y_memused }, { "Sys", "memTotal", y_memtotal }, { "Sys", "diskTotal", y_disktotal }, { "Sys", "diskFree", y_diskfree },
    { "Sys", "link", y_link }, { "Sys", "bluetooth", y_bluetooth }, { "Sys", "testLink", y_testlink }, { "Sys", "listens", y_listens }, { "Sys", "sharing", y_sharing }, { "Sys", "apps", y_apps }, { "Screen", "icon(_,_,_)", s_icon }, { "Sys", "card", y_card }, { "Sys", "graphics", y_graphics }, { "Sys", "claudeActive", y_active }, { "Sys", "readonly", y_ro }, { "Sys", "dirty", y_dirty }, { "Sys", "modules", y_mods }, { "Sys", "ticks", y_ticks }, { "Sys", "cursorShown", y_curs }, { "Sys", "mouseX", y_mx }, { "Sys", "mouseY", y_my }, { "Sys", "mouse", y_mouse }, { "Sys", "battery_", y_bat }, { "Sys", "installer", y_inst }, { "Sys", "volume", y_volume }, { "Sys", "song", y_song }, { "Sys", "play(_)", y_play }, { "Sys", "temperature", y_temp }, { "Sys", "fanSpeed", y_fan }, { "Sys", "network", y_net }, { "Sys", "firewall", y_wall }, { "Sys", "args", y_args },
    { "Sys", "clock_", y_clock }, { "Sys", "status(_,_)", y_status }, { "Sys", "notify(_,_)", y_notify }, { "Sys", "unread", y_unread }, { "Sys", "statusText", y_stext }, { "Sys", "statusAge", y_sage }, { "Sys", "statusColor", y_scol }, { "Sys", "run(_)", y_run }, { "Sys", "key_(_)", y_key }, { "Sys", "sleep(_)", y_sleep }, { "Sys", "interrupted", y_intr },
    { "Sys", "tab", y_tab }, { "Sys", "tiles", y_tiles }, { "Sys", "workspace(_)", y_space }, { "Sys", "tabs", y_tabs }, { "Sys", "goTab(_)", y_gotab }, { "Sys", "edit(_)", y_edit }, { "Sys", "themes", y_themes }, { "Sys", "setTheme(_)", y_settheme }, { "Sys", "themeColor(_)", y_themecolor },
    { "Term", "write(_)", t_write }, { "Term", "clear()", t_clear },
    { "File", "read(_)", f_read }, { "File", "read(_,_)", f_read }, { "File", "write(_,_)", f_write }, { "File", "readSealed(_)", f_rsealed }, { "File", "writeSealed(_,_)", f_wsealed }, { "File", "sealedName(_)", f_nsealed }, { "File", "remove(_)", f_remove }, { "File", "trash(_)", f_trash }, { "File", "untrash(_)", f_back }, { "File", "trashDrop(_)", f_drop }, { "File", "trashList", f_bin }, { "File", "makeDir(_)", f_mkdir }, { "File", "exists(_)", f_exists }, { "File", "copy(_,_)", f_copy }, { "File", "list_(_)", f_list },
    { "Web", "fetch_(_,_)", w_fetch }, { "Web", "fetch_(_,_,_)", w_fetch }, { "Web", "join(_,_)", w_join }, { "Web", "network", y_net },
    { "Page", "open(_)", p_open }, { "Page", "show(_,_,_,_)", p_show }, { "Page", "move(_)", p_move }, { "Page", "past(_)", p_past }, { "Page", "stop()", p_stop }, { "Page", "view(_,_,_,_)", p_view }, { "Page", "click()", p_click }, { "Page", "key()", p_key }, { "Page", "next(_)", p_next }, { "Page", "enter()", p_enter },
    { "Page", "glide(_)", p_glide }, { "Page", "side(_)", p_side }, { "Page", "find(_,_)", p_find }, { "Page", "info_(_)", p_info }, { "Page", "state_(_)", p_state }, { "Page", "reader_(_)", p_reader }, { "Page", "scripts_(_)", p_scripts }, { "Page", "save(_)", p_save },
    { "Commands", "add(_,_,_)", c_add }, { "Tabs", "add(_,_)", tb_add }, { "Tabs", "add(_,_,_)", tb_add3 }, { "Tabs", "panel", tb_panel }, { "Tabs", "system(_)", tb_system }, { "Screen", "later()", s_later }, { "Sys", "log(_)", y_log }, { "Sys", "open(_)", y_openfile }, { "Sys", "dragX", y_dragx }, { "Sys", "dragY", y_dragy }, { "Sys", "fontSize", y_fh }, { "Sys", "firmware", y_firmware }, { "Sys", "safeMode", y_safe }, { "Sys", "unsaved", y_unsaved }, { "Sys", "openFirefox()", y_ffopen }, { "Term", "open()", y_term }, { "Commands", "has(_)", c_has }, { "Programs", "names", pg_names }, { "Text", "lower(_)", x_lower }, { "Timer", "after(_,_)", tm_once }, { "Sys", "processes_", y_procs }, { "Sys", "threads", y_threads }, { "Interface", "set(_)", ui_set },
    { "Timer", "every(_,_)", tm_add0 }, { "Programs", "folder", pg_folder }, { "Programs", "running", pg_running }, { "Programs", "apps", pg_apps }, { "Programs", "scan()", pg_scan }, { "Programs", "scanned", pg_known },
    { "Session", "get(_)", se_get }, { "Session", "set(_,_)", se_set }, { "Session", "onSleep(_)", se_sleep },
    { "Claude", "state_", y_claude }, { "Themes", "clear()", th_clear }, { "Themes", "get(_)", th_get }, { "Themes", "set(_,_,_)", th_set }, { "File", "changes(_)", f_changes }, { "Sys", "booting", y_booting }, { "Keys", "clear()", ks_clear }, { "Keys", "set(_,_,_)", ks_set }, { "Keys", "run(_,_,_)", ks_run }, { "Keys", "list(_)", ks_list }, { "Keys", "of(_)", ks_of }, { "Themes", "add_(_,_,_)", th_add }, { 0, 0, 0 } };
static WrenForeignMethodFn bind(WrenVM *vm, const char *module, const char *cls, bool isStatic, const char *sig) {
    int i; WrenForeignMethodFn f = 0;
    if (strcmp(module, "silden")) return 0;
    if (!strcmp(cls, "Net")) { net_api(vm, sig, &f); return f; }
    if (!strcmp(cls, "Html")) { html_api(vm, sig, &f); return f; }
    for (i = 0; binds[i].cls; i++) if (!strcmp(binds[i].cls, cls) && !strcmp(binds[i].sig, sig)) return binds[i].fn;
    windows_api(vm, cls, sig, &f); return f;
}

/* ---- errors, output, imports ---- */
static void on_write(WrenVM *vm, const char *t) { con_write(t, strlen(t)); }
struct err { WrenVM *vm; WrenErrorType type; const char *module; int line; const char *msg; };
static int err_main(void *a);
static void on_error(WrenVM *vm, WrenErrorType type, const char *module, int line, const char *msg) {
    if (thread_id()) { struct err e; e.vm = vm; e.type = type; e.module = module; e.line = line; e.msg = msg; on_main(err_main, &e); return; }
    if (type == WREN_ERROR_COMPILE) {
        printf(T_BAD "%s:%d: %s" T_TEXT "\n", module, line, msg);
        if (!cc_errline) { snprintf(cc_errfile, sizeof cc_errfile, "%s", module); cc_errline = line; snprintf(cc_errmsg, sizeof cc_errmsg, "%s", msg); }
    } else if (type == WREN_ERROR_RUNTIME) {
        printf(T_BAD "Error: %s" T_TEXT "\n", msg); snprintf(cc_errmsg, sizeof cc_errmsg, "%s", msg); cc_errline = 0;
    } else {
        if (strcmp(module, "silden")) printf(T_SUB "  at %s line %d in %s" T_TEXT "\n", module, line, msg);
        if (!cc_errline && module[0] == '/') { snprintf(cc_errfile, sizeof cc_errfile, "%s", module); cc_errline = line; }
    }
}
static int err_main(void *a) { struct err *e = a; on_error(e->vm, e->type, e->module, e->line, e->msg); return 0; }
static void free_src(WrenVM *vm, const char *name, WrenLoadModuleResult r) { free((void *)r.source); }
struct lm { WrenVM *vm; const char *name; WrenLoadModuleResult r; };
static int load_main(void *a);
extern void (*load_step)(int i, int n, const char *name);
static WrenLoadModuleResult load_mod(WrenVM *vm, const char *name) {
    WrenLoadModuleResult r; char p[400];
    if (thread_id()) { struct lm l; l.vm = vm; l.name = name; on_main(load_main, &l); return l.r; }     /* files are for the main core */
    memset(&r, 0, sizeof r);
    if (!strcmp(name, "silden")) { snprintf(p, sizeof p, "/system/snap/%s/src/kernel/silden.wren", sys.snapshot); r.source = read_file(p, 0); if (!r.source) r.source = read_file("/src/kernel/silden.wren", 0); r.onComplete = free_src; return r; }
    snprintf(p, sizeof p, "%s%s%s", name[0] == '/' ? "" : "/src/live/", name, strstr(name, ".wren") ? "" : ".wren");
    if (load_step && !strncmp(p, "/src/", 5)) { char q[500]; snprintf(q, sizeof q, "/system/snap/%s%s", sys.snapshot, p); r.source = read_file(q, 0); }      /* at the start: as it was in the snapshot */
    if (!r.source) r.source = read_file(p, 0); r.onComplete = free_src;
    return r;
}
/* what a program imports lies in its own folder: import "Modules/Core/text" */
static const char *resolve(WrenVM *vm, const char *importer, const char *name) {
    const char *p = me(vm) ? me(vm)->path : "", *e; char *r; if (!strcmp(name, "silden") || name[0] == '/' || strnicmp(p, PROGS, strlen(PROGS)) || !(e = strchr(p + strlen(PROGS), '/'))) return name;
    r = malloc((e - p) + strlen(name) + 8); sprintf(r, "%.*s/%s%s", (int)(e - p), p, name, strstr(name, ".wren") ? "" : ".wren"); return r;
}
static int load_main(void *a) { struct lm *l = a; l->r = load_mod(l->vm, l->name); return 0; }
static void *wren_mem(void *p, size_t n, void *ud) { if (!n) { free(p); return 0; } return realloc(p, n); }
static WMod *new_vm(const char *path) {
    WrenConfiguration c; WMod *m = calloc(1, sizeof *m);
    wrenInitConfiguration(&c);
    c.resolveModuleFn = resolve; c.reallocateFn = wren_mem; c.loadModuleFn = load_mod; c.bindForeignMethodFn = bind; c.writeFn = on_write; c.errorFn = on_error;
    c.initialHeapSize = 1 << 20; c.minHeapSize = 256 << 10; c.heapGrowthPercent = 50;
    strncpy(m->path, path, 255);
    m->vm = wrenNewVM(&c); wrenSetUserData(m->vm, m);
    return m;
}
static void free_vm(WMod *m) {
    net_forget(m); timers_drop(m); if (payer == m) pay(0);
    WrenHandle **h[] = { &m->host, &m->h_draw, &m->h_key, &m->h_call, &m->h_chrome }; int i;
    if (!m->dead) { for (i = 0; i < 5; i++) if (*h[i]) wrenReleaseHandle(m->vm, *h[i]); wrenFreeVM(m->vm); }   /* a VM stopped half-way is left alone */
    free(m);
}

/* ---- calling into a module ---- */
static int call_result;
static int do_wcall(void *a) { WrenHandle *h = a; call_result = wrenCall(calling->vm, h); return call_result; }
static int host(WMod *m) {
    if (m->dead) return 0;
    if (!m->host) {
        wrenEnsureSlots(m->vm, 1); wrenGetVariable(m->vm, "silden", "Host_", 0); m->host = wrenGetSlotHandle(m->vm, 0);
        m->h_draw = wrenMakeCallHandle(m->vm, "draw(_,_,_,_,_)"); m->h_key = wrenMakeCallHandle(m->vm, "key(_,_,_,_,_,_)");
        m->h_call = wrenMakeCallHandle(m->vm, "call(_,_)"); m->h_chrome = wrenMakeCallHandle(m->vm, "chrome(_)");
    }
    wrenEnsureSlots(m->vm, 8); wrenSetSlotHandle(m->vm, 0, m->host);
    return 1;
}
void wren_reload(WMod *m);
/* runs a prepared call; 1 = fine, 0 = error (already reported) */
static int wcall(WMod *m, WrenHandle *h, const char *what) {
    WMod *pc = calling; int r;
    { WMod *was = pay(m); calling = m; m->busy++; r = guarded(do_wcall, h, what); m->busy--; calling = pc; pay(was); }
    if (!pc && want_redraw) { want_redraw = 0; redraw(); }   /* draw what had to wait */
    if (r == -1000) { m->dead = 1; if (last_was_break) wren_reload(m); return 0; }   /* stopped half-way: the VM is not safe to use again */
    return r == WREN_RESULT_SUCCESS;
}
static const char *short_name(WMod *m) { const char *s = strrchr(m->path, '/'); return s ? s + 1 : m->path; }
static int call_cmd(int argc, char **argv) {
    Ref *r = cmd_ctx; int i;
    if (!r || !host(r->m)) return -1;
    wrenSetSlotHandle(r->m->vm, 1, r->obj); wrenSetSlotNewList(r->m->vm, 2);
    for (i = 1; i < argc; i++) { wrenSetSlotString(r->m->vm, 3, argv[i]); wrenInsertInList(r->m->vm, 2, -1, 3); }
    return wcall(r->m, r->m->h_call, argv[0]) ? 0 : 1;
}
static void tab_draw(Rect v) {
    Tab *t = &sys.tabs[sys.tab]; Ref *r = t->ctx;
    if (!r || !host(r->m)) return;
    if (r->m->busy) { want_redraw = 1; return; }          /* a Wren VM cannot be entered again while it runs */
    wrenSetSlotHandle(r->m->vm, 1, r->obj); wrenSetSlotDouble(r->m->vm, 2, v.x); wrenSetSlotDouble(r->m->vm, 3, v.y); wrenSetSlotDouble(r->m->vm, 4, v.w); wrenSetSlotDouble(r->m->vm, 5, v.h);
    if (!wcall(r->m, r->m->h_draw, t->name) && sys.tabs[sys.tab].ctx == r) { t->draw = 0; t->key = 0; set_status(C_BAD, "Tab %s stopped after an error. Fix and save %s.", t->name, short_name(r->m)); }
}
static int tab_keyfn(Key k) {
    Tab *t = &sys.tabs[sys.tab]; Ref *r = t->ctx;
    if (!r || !host(r->m) || r->m->busy) return 0; lastk = k;
    wrenSetSlotHandle(r->m->vm, 1, r->obj); key_slots(r->m->vm, k, 2);
    if (!wcall(r->m, r->m->h_key, t->name)) return 1;
    return !r->m->dead && wrenGetSlotType(r->m->vm, 0) == WREN_TYPE_BOOL && wrenGetSlotBool(r->m->vm, 0);
}
/* the same for an object that is no tab */
int wren_draw(void *p, Rect v) {
    Ref *r = p; if (!host(r->m)) return 0; if (r->m->busy) { want_redraw = 1; return -1; }
    wrenSetSlotHandle(r->m->vm, 1, r->obj); wrenSetSlotDouble(r->m->vm, 2, v.x); wrenSetSlotDouble(r->m->vm, 3, v.y); wrenSetSlotDouble(r->m->vm, 4, v.w); wrenSetSlotDouble(r->m->vm, 5, v.h); return wcall(r->m, r->m->h_draw, short_name(r->m));
}
int wren_key(void *p, Key k) {                                    /* 1 it was used, 0 not, -1 an error */
    Ref *r = p; if (!host(r->m)) return -1; if (r->m->busy) return 0; lastk = k; wrenSetSlotHandle(r->m->vm, 1, r->obj); key_slots(r->m->vm, k, 2);
    if (!wcall(r->m, r->m->h_key, short_name(r->m)) || r->m->dead) return -1; return wrenGetSlotType(r->m->vm, 0) == WREN_TYPE_BOOL && wrenGetSlotBool(r->m->vm, 0);
}
int wren_open(void *p, const char *arg) { Ref *r = p; WrenHandle *h; int ok; if (!host(r->m)) return 0; if (r->m->busy) return 1; wrenSetSlotHandle(r->m->vm, 1, r->obj); wrenSetSlotString(r->m->vm, 2, arg); h = wrenMakeCallHandle(r->m->vm, "open(_,_)"); ok = wcall(r->m, h, short_name(r->m)); if (!r->m->dead) wrenReleaseHandle(r->m->vm, h); return ok; }
extern void (*safe_chrome)(void);
static void ui_draw(void) {
    Ref *r = chrome_ref;
    if (r && host(r->m) && r->m->busy) { want_redraw = 1; return; }
    if (r && host(r->m)) { wrenSetSlotHandle(r->m->vm, 1, r->obj); if (wcall(r->m, r->m->h_chrome, "interface")) return; }
    chrome_ref = 0; sys.chrome = safe_chrome; safe_chrome(); set_status(C_BAD, "The interface script stopped: using the built-in one");
}
static void run_sleep(void *a) { Ref *r = a; if (host(r->m)) { wrenSetSlotHandle(r->m->vm, 0, r->m->host); wrenSetSlotHandle(r->m->vm, 1, r->obj); { WrenHandle *h = wrenMakeCallHandle(r->m->vm, "sleep(_)"); wcall(r->m, h, "sleep"); if (!r->m->dead) wrenReleaseHandle(r->m->vm, h); } } }

/* ---- timers: Timer.every(milliseconds) { ... } goes on while the module is loaded, whatever tab is open ---- */
typedef struct Tm { struct Tm *next; Ref *r; int ms, once; u64 due; } Tm; static Tm *tms;
static void tm_add(WrenVM *vm) { Tm *t = calloc(1, sizeof *t); t->r = ref(vm, 2); t->ms = NUM(1) < 20 ? 20 : NUM(1); t->due = ticks_ms() + t->ms; t->next = tms; tms = t; }
static void tm_once(WrenVM *vm) { tm_add(vm); tms->once = 1; }
static void timers_drop(void *m) { Tm **p = &tms, *t; while ((t = *p)) if (t->r->m == m) { *p = t->next; free(t->r); free(t); } else p = &t->next; }
/* from the main loop; how long until the next one wants to run */
int wren_tick(void) {
    Tm *t; u64 n = ticks_ms(); int least = 500, d; WMod *bad = 0, *m; if (calling) return least;
    for (m = wmods; m; m = m->next) if (m->quit && !m->busy) { wren_quit(m); redraw(); break; }
    { Tm **p = &tms; while ((t = *p)) if (t->once == 2) { *p = t->next; free(t->r); free(t); } else p = &t->next; }
    for (t = tms; t; t = t->next) { if (t->once == 2) continue; if (t->due <= n && !t->r->m->busy && host(t->r->m)) { WMod *m = t->r->m; t->due = n + t->ms; if (t->once) t->once = 2; wrenSetSlotHandle(m->vm, 1, t->r->obj); { WrenHandle *h = wrenMakeCallHandle(m->vm, "sleep(_)"); if (!wcall(m, h, "timer")) { bad = m; break; } wrenReleaseHandle(m->vm, h); } } d = (int)(t->due > ticks_ms() ? t->due - ticks_ms() : 0); if (d < least) least = d; }
    if (bad) { WMod *m; for (m = wmods; m && m != bad; m = m->next); if (m) { timers_drop(m); set_status(C_BAD, "A timer of %s stopped after an error", short_name(m)); } return 500; }
    return least < 10 ? 10 : least;
}
/* ---- loading ---- */
static int ends(const char *s, const char *e) { int a = strlen(s), b = strlen(e); return a >= b && !stricmp(s + a - b, e); }
int is_wren(const char *p) { return ends(p, ".wren"); }
int is_program(void *o) { WMod *m; for (m = wmods; m; m = m->next) if (m == o) return in_program(m->path); return 0; }
int is_wren_module(void *o) { WMod *m; for (m = wmods; m; m = m->next) if (m == o) return 1; return 0; }
int wren_owns_chrome(void *o) { return chrome_ref && chrome_ref->m == o; }
void wren_unload(const char *path) {
    WMod **pp, *m;
    for (pp = &wmods; (m = *pp); pp = &m->next) if (!stricmp(m->path, path)) { *pp = m->next; unregister(m); win_forget(m); if (chrome_ref && chrome_ref->m == m) chrome_ref = 0; free_vm(m); sys.nmodules--; return; }
}
struct interp { WMod *m; const char *src; };
static int do_interp(void *a) { struct interp *i = a; return wrenInterpret(i->m->vm, i->m->path, i->src); }
/* load or replace a .wren file; the old version keeps running if the new one has an error */
int wren_load(const char *path, const char *src) {
    WMod *m, *old; char *b = (char *)src; int r; struct interp in; void *o = cur_owner; Tab save[12]; int ns = sys.ntabs, st = sys.tab, keep_id;
    if (!stricmp(path, "/src/config/settings.wren")) return wren_load("/src/live/settings.wren", 0) && wren_load("/src/live/config.wren", 0);      /* those two use it */
    if (!b && !(b = read_file(path, 0))) { printf(T_BAD "cannot read %s" T_TEXT "\n", path); return 0; }
    cc_errline = 0; cc_errfile[0] = cc_errmsg[0] = 0;
    for (old = wmods; old && stricmp(old->path, path); old = old->next);
    keep_id = old ? old->id : 0; m = new_vm(path); in.m = m; in.src = b;
    { WMod *t = new_vm(path); int bad; (*nobreak)++;              /* check that it compiles before the old version is removed */
      bad = !wrenCompileSource(t->vm, path, b, false, true); (*nobreak)--; free_vm(t);
      if (bad) { if (b != src) free(b); free_vm(m); return 0; } }
    memcpy(save, sys.tabs, sizeof save);
    if (old) wren_unload(path);
    m->next = wmods; wmods = m; sys.nmodules++;
    cur_owner = m; calling = m; m->id = keep_id ? keep_id : ++wserial; { WMod *was = pay(m); m->busy++; r = guarded(do_interp, &in, short_name(m)); m->busy--; pay(was); } calling = 0; cur_owner = o;
    if (b != src) free(b);
    if (r != WREN_RESULT_SUCCESS) { if (r == -1000) m->dead = 1; wren_unload(path); return 0; }
    if (strstr(path, "themes.wren")) { void themes_done(void); themes_done(); }
    { int i; for (i = 0; i < sys.ntabs; i++) if (st < ns && !strcmp(sys.tabs[i].name, save[st].name)) sys.tab = i; }   /* stay on the same tab */
    return 1;
}
/* ---- Task: Wren code on another processor thread ----
 * Each task has a virtual machine of its own, so nothing is shared: numbers, strings, booleans and lists of those are
 * copied in and out. What a script calls in the system (Screen, File, Term ...) runs on the main core while it waits. */
typedef struct { int used, serial, id, ok; WMod *m, *owner; char *src; WrenHandle *arg; } WTask;
static WTask wt[64]; static int wt_serial;
extern void (*wren_foreign)(WrenVM *vm, WrenForeignMethodFn fn);
struct fc { WrenVM *vm; WrenForeignMethodFn fn; };
static int foreign_main(void *a) { struct fc *f = a; WMod *c = calling, *m = me(f->vm); calling = m; m->busy++; f->fn(f->vm); m->busy--; calling = c; return 0; }
static void foreign_call(WrenVM *vm, WrenForeignMethodFn fn) { if (thread_id()) { struct fc f; f.vm = vm; f.fn = fn; on_main(foreign_main, &f); } else fn(vm); }
static void copy_value(WrenVM *a, int sa, WrenVM *b, int sb) {
    int n, i; const char *p;
    switch (wrenGetSlotType(a, sa)) {
        case WREN_TYPE_BOOL: wrenSetSlotBool(b, sb, wrenGetSlotBool(a, sa)); break;
        case WREN_TYPE_NUM: wrenSetSlotDouble(b, sb, wrenGetSlotDouble(a, sa)); break;
        case WREN_TYPE_STRING: p = wrenGetSlotBytes(a, sa, &n); wrenSetSlotBytes(b, sb, p, n); break;
        case WREN_TYPE_LIST:
            wrenEnsureSlots(a, sa + 2); wrenEnsureSlots(b, sb + 2); wrenSetSlotNewList(b, sb);
            for (n = wrenGetListCount(a, sa), i = 0; i < n && sa < 40; i++) { wrenGetListElement(a, sa, i, sa + 1); copy_value(a, sa + 1, b, sb + 1); wrenInsertInList(b, sb, -1, sb + 1); }
            break;
        default: wrenSetSlotNull(b, sb);
    }
}
static int wt_run(void *a) {
    WTask *t = a; WrenVM *vm = t->m->vm; WrenHandle *h;
    if (wrenInterpret(vm, "task", t->src) != WREN_RESULT_SUCCESS) return 0;
    wrenEnsureSlots(vm, 2); wrenGetVariable(vm, "task", "Task_", 0); wrenSetSlotHandle(vm, 1, t->arg); h = wrenMakeCallHandle(vm, "call(_)");
    t->ok = wrenCall(vm, h) == WREN_RESULT_SUCCESS;
    return t->ok;
}
static void wt_free(WTask *t) { t->used = 0; if (!t->m->dead) { wrenReleaseHandle(t->m->vm, t->arg); } free_vm(t->m); free(t->src); }
static WTask *wt_find(WrenVM *vm, int slot) { int i, s = wrenGetSlotType(vm, slot) == WREN_TYPE_NUM ? NUM(slot) : 0; for (i = 0; i < 64; i++) if (wt[i].used && wt[i].serial == s) return &wt[i]; return 0; }
static void k_cores(WrenVM *vm) { ret_num(vm, cores()); }
static void k_start(WrenVM *vm) {
    int i; WTask *t = 0; const char *code = STR(1); size_t n = strlen(code); WMod *o;
    for (i = 0; i < 64; i++) {                                    /* tasks whose script is gone are cleared away here */
        if (wt[i].used) { for (o = wmods; o && o != wt[i].owner; o = o->next); if (!o && task_done(wt[i].id)) { if (task_join(wt[i].id) == -1000) wt[i].m->dead = 1; wt_free(&wt[i]); } }
        if (!wt[i].used && !t) t = &wt[i];
    }
    if (!t) { wrenSetSlotNull(vm, 0); return; }
    memset(t, 0, sizeof *t); t->used = 1; t->serial = ++wt_serial; t->owner = me(vm); wren_foreign = foreign_call;
    t->src = malloc(n + 64); sprintf(t->src, strchr(code, '\n') ? "var Task_ = Fn.new {|arg|\n%s\n}\n" : "var Task_ = Fn.new {|arg| %s }\n", code);
    t->m = new_vm("task"); wrenEnsureSlots(t->m->vm, 1); copy_value(vm, 2, t->m->vm, 0); t->arg = wrenGetSlotHandle(t->m->vm, 0);
    t->id = spawn(wt_run, t); if (t->id < 0) { wt_free(t); wrenSetSlotNull(vm, 0); return; }
    ret_num(vm, t->serial);
}
static void k_done(WrenVM *vm) { WTask *t = wt_find(vm, 1); ret_bool(vm, !t || task_done(t->id)); }
static void k_result(WrenVM *vm) {                                /* [worked, value] */
    WTask *t = wt_find(vm, 1); int r = t ? task_join(t->id) : 0;
    wrenEnsureSlots(vm, 4); wrenSetSlotNewList(vm, 0); wrenSetSlotBool(vm, 2, r == 1); wrenInsertInList(vm, 0, -1, 2);
    if (r == 1) copy_value(t->m->vm, 0, vm, 2); else wrenSetSlotNull(vm, 2);
    wrenInsertInList(vm, 0, -1, 2);
    if (t) { if (r == -1000) t->m->dead = 1; wt_free(t); }
}
static void k_stop(WrenVM *vm) { WTask *t = wt_find(vm, 1); if (t) { if (!task_done(t->id)) t->m->dead = 1; task_stop(t->id); wt_free(t); } }
/* ---- for proc.c ---- */
size_t wren_bytes(WrenVM *vm);
void wren_sample(u64 d) { WMod *m; if (payer) pay(payer); for (m = wmods; m; m = m->next) { m->load = (int)((m->used - m->seen) * 1000 / d); if (m->load > 1000) m->load = 1000; m->seen = m->used; } }
static void wname(WMod *m, char *o, int n) { const char *s = m->path, *e; if (in_program(s) && (e = strchr(s + strlen(PROGS), '/'))) snprintf(o, n, "%.*s", (int)(e - s - strlen(PROGS)), s + strlen(PROGS)); else snprintf(o, n, "%s", short_name(m)); }
int wren_procs(Proc *p, int max) {
    WMod *m; int n = 0; for (m = wmods; m && n < max; m = m->next) { Proc *q = &p[n++]; memset(q, 0, sizeof *q); q->id = m->id; wname(m, q->name, 64); strcpy(q->kind, in_program(m->path) ? "program" : is_builtin(m->path) ? "built-in" : "interface"); q->cpu = m->load; q->ms = m->used / tsc_ms(); q->mem = wren_bytes(m->vm); q->busy = m->busy > 0 || m->load > 0; } return n;
}
int wren_task(int job, char *who) { int i; for (i = 0; i < 64; i++) if (wt[i].used && wt[i].id == job) { WMod *o; for (o = wmods; o; o = o->next) if (o == wt[i].owner) { wname(o, who, 24); return 1; } } return 0; }
/* ends a program; one that asks for it itself (or waits in a call of its own) is ended when it is back. 1: done, 2: soon */
static int wren_quit(WMod *m) { if (m->busy) { m->quit = 1; return 2; } wren_unload(m->path); return 1; }
static void y_procs(WrenVM *vm) {
    Proc *p = calloc(200, sizeof *p); int i, n = p ? proc_list(p, 200) : 0; wrenEnsureSlots(vm, 3); wrenSetSlotNewList(vm, 0);
    for (i = 0; i < n; i++) {
        wrenSetSlotNewList(vm, 1); wrenSetSlotDouble(vm, 2, p[i].id); wrenInsertInList(vm, 1, -1, 2); wrenSetSlotString(vm, 2, p[i].name); wrenInsertInList(vm, 1, -1, 2); wrenSetSlotString(vm, 2, p[i].kind); wrenInsertInList(vm, 1, -1, 2);
        wrenSetSlotDouble(vm, 2, p[i].cpu / 10.0); wrenInsertInList(vm, 1, -1, 2); wrenSetSlotDouble(vm, 2, (double)p[i].mem); wrenInsertInList(vm, 1, -1, 2); wrenSetSlotDouble(vm, 2, (double)p[i].ms); wrenInsertInList(vm, 1, -1, 2); wrenSetSlotBool(vm, 2, p[i].busy); wrenInsertInList(vm, 1, -1, 2); wrenInsertInList(vm, 0, -1, 1);
    }
    free(p);
}
static void y_threads(WrenVM *vm) { int i, k; cpu_usage(); wrenEnsureSlots(vm, 3); wrenSetSlotNewList(vm, 0); for (i = 0; i <= smp_count(); i++) { wrenSetSlotNewList(vm, 1); for (k = 0; k < 2; k++) { wrenSetSlotDouble(vm, 2, k ? smp_load(i) : smp_core(i)); wrenInsertInList(vm, 1, -1, 2); } wrenInsertInList(vm, 0, -1, 1); } }
void wren_reload(WMod *m) { char p[256]; strcpy(p, m->path); printf(T_SUB "  restarting %s" T_TEXT "\n", short_name(m)); wren_load(p, 0); }
/* run a .wren file once, like a program: the arguments are in Sys.args */
int wren_run(const char *path, const char *src, int argc, char **argv) {
    WMod *m = new_vm(path); struct interp in; char *b = (char *)src; int r;
    if (!stricmp(path, "/src/config/settings.wren")) return wren_load("/src/live/settings.wren", 0) && wren_load("/src/live/config.wren", 0);      /* those two use it */
    if (!b && !(b = read_file(path, 0))) { printf(T_BAD "cannot read %s" T_TEXT "\n", path); free_vm(m); return -1; }
    cc_errline = 0; run_args = argv + 1; run_argc = argc - 1; in.m = m; in.src = b;
    m->next = wmods; wmods = m;                                      /* registered while it runs, so its own commands work */
    m->id = ++wserial; { WMod *was = pay(m); calling = m; m->busy++; r = guarded(do_interp, &in, short_name(m)); m->busy--; calling = 0; pay(was); }
    if (r == -1000) m->dead = 1;
    { WMod **pp; for (pp = &wmods; *pp; pp = &(*pp)->next) if (*pp == m) { *pp = m->next; break; } }
    unregister(m); if (chrome_ref && chrome_ref->m == m) chrome_ref = 0, sys.chrome = safe_chrome;
    free_vm(m); if (b != src) free(b); run_args = 0; run_argc = 0;
    return r == WREN_RESULT_SUCCESS ? 0 : -1;
}
int wren_modules(char names[][64], int max) { WMod *m; int n = 0; for (m = wmods; m && n < max; m = m->next) strncpy(names[n++], short_name(m), 63); return n; }

/* ---- programs: every folder in /home/programs with a main.wren is one, or with a main.py, main.js, main.lua or main.c: those run in the terminal ---- */
extern const char *const lang_ends[]; static int prog_main(const char *name, char *p, int n) {      /* 0 none, 1 Wren, 2 another language */
    int i; snprintf(p, n, PROGS "%s/main.wren", name); if (exists(p) == 1) return 1; for (i = 0; lang_ends[i]; i++) { snprintf(p, n, PROGS "%s/main%s", name, lang_ends[i]); if (exists(p) == 1) return 2; } snprintf(p, n, PROGS "%s/main.c", name); return exists(p) == 1 ? 2 : 0;
}
int find_program(const char *name, char *real, int n) {                       /* capital letters do not matter */
    Entry *e; int i, k = list_dir("/home/programs", &e), ok = 0; char p[400]; if (k < 0) return 0;
    for (i = 0; i < k && !ok; i++) if (e[i].dir && !stricmp(e[i].name, name)) { if (prog_main(e[i].name, p, sizeof p)) snprintf(real, n, "%s", e[i].name), ok = 1; } free(e); return ok;
}
int program_close(void *o) { WMod *m; for (m = wmods; m; m = m->next) if (m == o) return wren_quit(m); return 0; }
static void program_tab(const char *path) { WMod *m; int i; for (m = wmods; m; m = m->next) if (!stricmp(m->path, path)) for (i = 0; i < sys.ntabs; i++) if (sys.tabs[i].owner == m) { sys.tab = i; return; } }
int program_open(const char *name, int argc, char **argv) {
    char real[200], p[400]; WMod *m; int ok; if (!find_program(name, real, sizeof real)) return -1; if (prog_main(real, p, sizeof p) == 2) { if (sys.tab) { go_tab("TERMINAL"); redraw(); } ok = cc_run(p, 0, argc, argv); return ok < 0 && ok != -1000 ? 1 : ok; }
    for (m = wmods; m && stricmp(m->path, p); m = m->next); if (!m) { run_args = argv + 1; run_argc = argc - 1; ok = wren_load(p, 0); run_args = 0; run_argc = 0; if (!ok) { printf(T_BAD "%s did not start." T_TEXT "\n", real); return 1; } }
    program_tab(p); return 0;
}
/* the editor has saved a file: if it belongs to a program that runs, that starts again. 1 yes, 0 not running, -1 it has an error */
int program_saved(const char *path) {
    char p[400]; const char *e; WMod *m; int tab = sys.tab; if (strnicmp(path, PROGS, strlen(PROGS)) || !(is_wren(path) || ends(path, "/Data/settings.txt")) || !(e = strchr(path + strlen(PROGS), '/'))) return 0;
    snprintf(p, sizeof p, "%.*s/main.wren", (int)(e - path), path); for (m = wmods; m && stricmp(m->path, p); m = m->next); if (!m) return 0; tab = wren_load(p, 0) ? 1 : -1; return tab;
}
int program_names(char names[][64], int max, int running) {
    Entry *e; int i, k, n = 0; char real[200], p[400]; WMod *m; if ((k = list_dir("/home/programs", &e)) < 0) return 0;
    for (i = 0; i < k && n < max; i++) if (e[i].dir && strlen(e[i].name) < 64 && find_program(e[i].name, real, sizeof real)) { snprintf(p, sizeof p, PROGS "%s/main.wren", real); for (m = wmods; m && stricmp(m->path, p); m = m->next); if (m || !running) strcpy(names[n++], real); } free(e); return n;
}
/* pkill network_tool, or the number that plist shows: ends a program. Firefox and its Linux count as one too */
int c_pkill(int c, char **v) {
    static char names[60][64]; char one[64]; int i, k, n = program_names(names, 60, 1), bad = 0; WMod *m;
    if (c < 2) { printf(T_SUB "usage: " T_TEXT "%s <program or ID>" T_SUB "   running now: " T_TEXT, v[0]); for (i = 0; i < n; i++) printf("%s%s", i ? ", " : "", names[i]); printf("%s\n", n ? "" : "none"); return 1; }
    for (k = 1; k < c; k++) {
        const char *w = v[k]; int id = *w >= '0' && *w <= '9' ? atoi(w) : 0;
        if (id == 2 || !stricmp(w, "firefox") || !stricmp(w, "steam") || !stricmp(w, "discord") || !stricmp(w, "linux")) { int web_on_(int k); run_command(*w == 'd' || *w == 'D' || (id == 2 && !web_on_(0) && !web_on_(1)) ? "discord close" : *w == 's' || *w == 'S' || (id == 2 && !web_on_(0)) ? "steam close" : *w == 'l' || *w == 'L' ? "linux stop" : "browser close"); continue; }
        for (m = wmods; m; m = m->next) { wname(m, one, 64); if (id ? m->id == id : !stricmp(one, w)) break; }
        if (m && in_program(m->path)) { if (wren_quit(m) == 1) printf("%s was stopped.\n", one); else printf("%s stops now.\n", one); continue; }
        bad = 1; if (m || id == 1 || !stricmp(w, "sildenOS")) printf(T_BAD "%s is a part of sildenOS and stays." T_TEXT "\n", m ? one : "That"); else printf(T_BAD "%s is not running." T_TEXT " " T_HI "plist" T_TEXT " shows what is.\n", w);
    }
    return bad;
}
/* the list of what starts with the PC. Its first line is #2: in lists from before 1.23 NETWORK_TOOL is taken out, once */
/* HTOP is SILDSCOPE since 1.38: the old one is put aside, and a wish to have it at the start goes on */
static void renamed(void) {
    char *t, *q; if (sys.readonly || exists(PROGS "HTOP/main.wren") != 1 || exists(PROGS "SILDSCOPE/main.wren") != 1) return; make_dir("/home/before-upgrade/programs"); if (!copy_path("/home/programs/HTOP", "/home/before-upgrade/programs/HTOP")) return; remove_path("/home/programs/HTOP");
    if ((t = read_file("/system/programs.cfg", 0)) && (q = strstr(t, "\nHTOP")) && (q[5] == '\n' || !q[5])) { char *b = calloc(1, strlen(t) + 8); if (b) { memcpy(b, t, q - t); strcat(b, "\nSILDSCOPE"); strcat(b, q + 5); write_file("/system/programs.cfg", b, strlen(b)); free(b); } } free(t);
}
void programs_boot(void) {
    char *t, *p, *e; int tab = sys.tab; renamed(); if (!(t = read_file("/system/programs.cfg", 0))) return;
    if (strncmp(t, "#2", 2)) { char *v[] = { "programs", "boot", "NETWORK_TOOL", "off", 0 }; if (find_program(v[2], (char[200]){0}, 200)) { size_t n; capture(0, 0); c_programs(4, v); capture(&p, &n); free(p); free(t); if (!(t = read_file("/system/programs.cfg", 0))) return; } }
    for (p = t; p && *p; p = e) { char *a[2]; if ((e = strchr(p, '\n'))) *e++ = 0; a[0] = p; a[1] = 0; if (*p && *p != '#') program_open(p, 1, a); } free(t); sys.tab = tab < sys.ntabs ? tab : 0; }
int c_programs(int c, char **v) {
    Entry *e; int i, k, n = 0; char p[400], real[200], *t; const char *x = c > 1 ? v[1] : "";
    if (!strcmp(x, "boot") && c > 3 && (!stricmp(v[2], "steam") || !stricmp(v[2], "discord") || !stricmp(v[2], "firefox"))) { char m[40]; snprintf(m, sizeof m, "%s boot %s", *v[2] == 's' || *v[2] == 'S' ? "steam" : *v[2] == 'd' || *v[2] == 'D' ? "discord" : "browser", !strcmp(v[3], "off") ? "off" : "on"); return run_command(m); }
    if ((!strcmp(x, "open") || !strcmp(x, "stop") || !strcmp(x, "boot")) && c > 2) {
        if (!find_program(v[2], real, sizeof real)) { printf(T_BAD "There is no program called %s in /home/programs." T_TEXT "\n", v[2]); return 1; } if (prog_main(real, p, sizeof p) == 2 && *x == 'b') { printf(T_BAD "%s is not written in Wren: it runs in the terminal until it ends, so it cannot start with the PC." T_TEXT "\n", real); return 1; }
        if (*x == 'o') return program_open(real, c - 2, v + 2); if (x[0] == 's') { WMod *m; for (m = wmods; m && stricmp(m->path, p); m = m->next); if (m) wren_quit(m); return 0; }
        { char *old = read_file("/system/programs.cfg", 0), *b = calloc(1, (old ? strlen(old) : 0) + 300), *q, *z; strcpy(b, "#2\n"); int on = c < 4 || strcmp(v[3], "off"); for (q = old; q && *q; q = z) { if ((z = strchr(q, '\n'))) *z++ = 0; if (*q && *q != '#' && stricmp(q, real)) strcat(b, q), strcat(b, "\n"); } if (on) strcat(b, real), strcat(b, "\n"); write_file("/system/programs.cfg", b, strlen(b)); free(b); free(old); printf("%s %s\n", real, on ? "starts with the PC." : "does not start with the PC."); return 0; }
    }
    if (!strcmp(x, "scan") && c == 2) { int n_ = apps_scan(); printf("%d programs and games besides those in /home/programs. PROGRAMS (F6) shows them.\n", n_); return 0; }
    if (!strcmp(x, "start") && c > 2) return apps_start(v[2]);
    if (!strcmp(x, "uninstall") && c > 2) return apps_remove(v[2], c > 3 && !strcmp(v[3], "yes"));
    if (!strcmp(x, "new") && c > 2) {
        static const char *const first[] = {      /* the same small program in every language; %s is its name */
            "# %s: what it does, in one line (PROGRAMS shows this)\nimport silden\n\nname = input(\"What is your name? \")\nprint(f\"Hello {name}, from Python\")\nprint(\"The processor is at\", silden.load(), \"%%\")\n# help() shows every function of silden\n",
            "// %s: what it does, in one line (PROGRAMS shows this)\nimport { load } from \"silden\";\n\nconst name = prompt(\"What is your name?\");\nconsole.log(`Hello ${name}, from JavaScript`);\nconsole.log(\"The processor is at\", load(), \"%%\");\n// help() shows every function of silden\n",
            "-- %s: what it does, in one line (PROGRAMS shows this)\nlocal silden = require(\"silden\")\n\nio.write(\"What is your name? \")\nlocal name = io.read()\nprint(\"Hello \" .. name .. \", from Lua\")\nprint(\"The processor is at\", silden.load(), \"%%\")\n-- help() shows every function of silden\n",
            "// %s: what it does, in one line (PROGRAMS shows this)\n#include \"silden.h\"\n\nint main(int argc, char **argv) {\n    char *name = read_line(\"What is your name? \");\n    printf(\"Hello %%s, from C\\n\", name);\n    printf(\"The processor is at %%d %%%%\\n\", cpu_usage());\n    return 0;\n}\n" };
        static const char *const ends_of[] = { "py", "js", "lua", "c" }, *const names[] = { "python", "javascript", "lua", "c" }; int which = -1; if (c > 3 && stricmp(v[3], "wren")) { for (i = 0; i < 4; i++) if (!stricmp(v[3], names[i]) || !stricmp(v[3], ends_of[i])) which = i; if (which < 0) { printf("programs new %s <wren, python, javascript, lua or c>\n", v[2]); return 1; } }
        if (strpbrk(v[2], "/\\:*?\"<>|") || strlen(v[2]) > 40) { printf("Not a good name for a folder.\n"); return 1; } snprintf(p, sizeof p, PROGS "%s", v[2]); if (exists(p)) { printf("%s is there already.\n", p); return 1; } make_dir("/home/programs"); make_dir(p); strcat(p, "/main."); strcat(p, which < 0 ? "wren" : ends_of[which]);
        t = malloc(1500); if (which >= 0) sprintf(t, first[which], v[2]); else sprintf(t, "// %s: what it does, in one line (PROGRAMS shows this)\nimport \"silden\" for Screen, Sys, Color, Text, Tabs, Timer, Programs\n\nclass Main {\n  construct new() { _count = 0 }\n\n  tick() { _count = _count + 1 }\n\n  draw(view) {\n    Screen.clear(view)\n    Screen.text(view.x + 2, view.y + 1, Color.hi, \"%s\")\n    Screen.text(view.x + 2, view.y + 3, Color.text, \"Running for %%(_count) s. Edit %%(Programs.folder)/main.wren and save: it starts again.\")\n  }\n\n  key(k) { false }\n}\n\nvar main = Main.new()\nTabs.add(\"%.14s\", main)\nTimer.every(1000) { main.tick() }\n", v[2], v[2], v[2]);
        i = write_file(p, t, strlen(t)); free(t); if (i) printf("Made %s. " T_HI "edit %s" T_TEXT " changes it, " T_HI "%s" T_TEXT " starts it.\n", p, p, v[2]); else printf(T_BAD "Could not write %s" T_TEXT "\n", p); return !i;
    }
    if (*x) { printf("usage: programs                      what there is\n       programs open | stop <name>   (just its name opens it as well; pkill <name> stops it too)\n       programs boot <name> on | off  start it with the PC\n       programs new <name>           a new one, to begin with; programs new <name> python, javascript, lua or c\n       programs scan                 looks for games of Steam and programs for Linux\n       programs start | uninstall <name>   Firefox, Steam, Discord, a game, a program for Linux; uninstall asks first\n"); return 1; }
    k = list_dir("/home/programs", &e); for (i = 0; i < k; i++) if (e[i].dir && find_program(e[i].name, real, sizeof real)) { char *q, *z; prog_main(real, p, sizeof p); t = read_file(p, 0); q = t; if (q) { while (*q && strchr("/ #-*", *q)) q++; if ((z = strchr(q, '\n'))) *z = 0; } printf(T_HI "  %-18s" T_TEXT "%.100s\n", real, q ? q : ""); free(t); n++; } if (k >= 0) free(e);
    if ((k = list_dir(PROGS "built-in", &e)) >= 0) { for (i = n = 0; i < k; i++) if (!e[i].dir) printf("%s" T_TEXT "%s", n++ ? "  " : T_SUB "  built-in          ", e[i].name); if (n) printf("\n"); free(e); n = 1; }
    if (!n) printf("No programs yet in /home/programs. " T_HI "programs new <name>" T_TEXT " makes one.\n"); return 0;
}
