/* Kernel-internal interfaces. */
#ifndef KERNEL_H
#define KERNEL_H
#include "efi.h"
#include "silden.h"
#define OS_NAME "sildenOS"
#define OS_VERSION "2.13"

extern Sys sys;
void net_tick(void); int c_net(int, char **); int c_firewall(int, char **); int c_testlink(int, char **); int c_ping(int, char **); int c_dns(int, char **); int c_get(int, char **);
int is_wren(const char *p); int wren_load(const char *path, const char *src); int wren_run(const char *path, const char *src, int argc, char **argv); void wren_unload(const char *path);
int wren_modules(char names[][64], int max); int is_wren_module(void *o); int wren_owns_chrome(void *o); int cc_is_c_module(void *o); extern void *cmd_ctx; extern void (*safe_chrome)(void);
const char *session_get(const char *k); void session_set(const char *k, const char *v); int net_link(char *o, int n, int *percent); void session_load(void); int session_resumed(void); void session_done(void); int go_sleep(const char *why); void session_forget(void *owner); int c_sleep(int, char **);
void term_save(const char *p); void term_restore(const char *p); void ed_session(int save);
void acpi_tick(void); int c_lid(int, char **);
/* cpu.c */
void cpu_init(void); void klog(const char *f, ...);
void cpu_idle(u64 tsc_ticks); u64 tsc_ms(void); int video_wc(void); u64 video_bench(void); void fb_range(int i, u64 *b, u64 *s); extern int video_direct; void video_init(void); int c_video(int, char **); u64 rdtsc_(void);
EFI_STATUS file_rw(EFI_FILE *f, u64 *n, void *p, int wr); void *page_alloc(size_t n); void page_free(void *p, size_t n); void *code_alloc(size_t n);
int guarded(int (*fn)(void *), void *arg, const char *what);    /* run code that may crash; result or -1000 */
void check_break(void);
void kbd_init(void); int c_keyboard(int c, char **v);
int c_wifi(int c, char **v); void wifi_halt(void); int c_bluetooth(int c, char **v); void bt_tick(void); void bt_halt(void); void bt_boot(void); int bt_finding(void); int c_fingerprint(int c, char **v); void fp_close(void); int bt_state(void);
typedef struct { char chip[60]; const char *why, *said, *name; int on, up, job, percent, number, asked, talks, result; } BtView; enum { BT_LOOKS = 1, BT_PAIRS, BT_STARTS, BT_STOPS, BT_BUSY }; enum { BT_LOOK, BT_PAIR, BT_ON, BT_OFF, BT_FORGET, BT_CANCEL, BT_YES, BT_NO, BT_JOIN };
void bt_view(BtView *o); int bt_paired(int i, const char **name, int *kind), bt_near(int i, const char **name, int *kind), bt_do(int what, int i), bt_wanted(char *o);      /* bluetooth.c */
int c_mouse(int, char **); int c_battery(int, char **); int c_cookies(int, char **); int c_js(int, char **); int c_linux(int, char **); int c_web(int, char **); int c_user(int, char **); int c_programs(int, char **); int c_pkill(int, char **); int c_plist(int, char **);
typedef struct { int id; char name[64], kind[16]; int cpu; u64 ms, mem; int busy; } Proc;   /* something that runs (proc.c); cpu: in 1/10 percent of one thread */
int proc_list(Proc *p, int max); int wren_procs(Proc *p, int max); int wren_task(int job, char *who); void wren_sample(u64 d); u64 main_busy_ms(void); u64 idle_cycles(void); int vm_load(u64 *ms); int vm_task(int job); int linux_memory(void); int smp_count(void); int smp_job(int i); int smp_load(int i); int smp_core(int i); int task_load(int id, u64 *ms); void smp_asleep(int on); void slow_step(const char *what, u64 since); int c_log(int, char **); int c_update(int, char **); int c_power(int, char **); void update_tick(void); void update_boot(void); int c_lock(int, char **); void popup_close(void); int c_browser(int, char **); void vm_halt(void); int vm_running(void); int linux_tab(void); int c_temp(int, char **); int c_fan(int, char **); void thermal_tick(void); void thermal_watch(void); void fan_release(void); void hotspot_clear(void);
int pointer_poll(Key *k); int pointer_pending(void); int pointer_events(EFI_EVENT *ev, int max); EFI_EVENT pointer_event(void); int pointer_wait_ms(void); int pointer_cell(int *x, int *y); void pointer_typed(void);
void reboot(int type);                    /* 0 reset, 2 power off */
u32 crc32(u32 crc, const void *p, size_t n);
/* smp.c: the other processor threads */
int thread_id(void);                      /* 0 = the main core */
int smp_exception(u64 vec, u64 *rip, u64 *rsp); int smp_guarded(int (*fn)(void *), void *arg, const char *what); void smp_unwind(int depth); void stop_program(void);
void *smp_page(void *p, size_t n); void smp_pages(void); void smp_serve(void); int smp_write(const char *s, size_t n); void smp_forget(u64 base, u64 size); void smp_stop(void);
int smp_ready(void); int smp_active(void); int waiting(int id); void smp_sample(u64 d, int load); int c_cores(int, char **);
void udelay(u64 us); int tick_fine(int on); int mapped(u64 a); extern int screen_hold, screen_held; void screen_keep(void); void splash_draw(void); void splash_go_on(int percent); void splash_step(int percent, const char *what); void splash_hint(const char *s); void splash_end(void); int zoom_show(int scale); void zoom_done(void); int zoom_on(void); int font_steps(int scale, int *exact, int *lo, int *hi); void pointer_early(void); extern void (*load_step)(int i, int n, const char *name); void scroll_off(void); void scroll_still(void); int scroll_in(int x, int y); int scroll_feed(int d); int scroll_settle(void); int scroll_row(int x, int y, int py_); void gesture_halt(void); void blackbox_init(void); int code_call(u64 v); void blackbox_begin(void); void blackbox_where(u64 rip, u64 rsp); void blackbox_show(void); const char *blackbox_text(void); void bb(const char *f, ...); int code_name(u64 a, char *o, int n); void raw_text(int row, const char *s); extern volatile u64 irq_rip, irq_rsp, irq_handler; extern volatile u32 irq_n; extern volatile int in_irq; extern void (*irq_lookout)(void); extern const char *volatile where; extern int blackbox_seen; void acpi_wait(void); void acpi_now(int w); int thermal_due(void); void thermal_read(void); void thermal_apply(void); int thermal_cool(int on); int pointer_busy(void);
/* windows.c: the windows from Wren. settings.c: what can be changed. script.c: how the two reach an object in a Wren machine: 0 it stopped with an error */
extern int tray_on; int tray_key(Key k); void tray_draw(void), spot_command(const char *c, int show), open_path(const char *p), win_toggle(const char *name), win_forget(void *owner), win_after(void), win_tick(void), windows_init(void); int win_open(const char *name, const char *arg); const char *win_name(void);
int setting_get(const char *what, char *o), setting_answer(char *o); void setting_do(const char *c, const char *name), system_set(void *ref), system_forget(void *owner);
/* keys.c: other keys (scope 0: everywhere, 1: in the editor). fs.c: how often a file was written, for scripts that want to know */
void keys_clear(void); const char *keys_set(int scope, const char *act, const char *list); int keys_run(int scope, const char *key, const char *what), keys_change(int scope, Key *k), keys_at(int scope, int i, const char **name, const char **what, const char **usual, char *now), file_changes(const char *path); void file_written(const char *a);
struct WrenVM; void *wren_keep(struct WrenVM *vm, int slot), *wren_owner(void *ref); int wren_busy(void *ref), wren_open(void *ref, const char *arg), wren_draw(void *ref, Rect v), wren_key(void *ref, Key k), wren_calling(void);
/* light.c: the brightness. wall.c: the picture behind the terminals. trash.c */
int light_get(void); int light_set(int p); int c_brightness(int c, char **v); const char *wall_name(void); void wall_tick(void); int wall_set(const char *n); void wall_next(int d); int c_wallpaper(int c, char **v);
int trash_wants(const char *p); int trash_put(const char *path, char *id, int n); int trash_list(void); int trash_get(int i, char *id, char *from, int *dir); int trash_back(const char *id, char *to, int n); int trash_drop(const char *id); void trash_tick(void); int c_trash(int c, char **v);
/* audio.c: sound */
void audio_tick(void); void audio_off(void); int audio_on(void); int audio_busy(void); int audio_volume(int *mute); int audio_blips(void); int audio_jingles(void); const char *audio_why(void); int audio_key(Key k); void audio_draw(void); void audio_blip(int bad); int audio_file(const char *f); const char *audio_song(int *at, int *all, int *stopped);
void audio_pause(void); void audio_stop(void); const char *audio_wrong(void); int c_volume(int c, char **v); int c_play(int c, char **v); int c_sound(int c, char **v);
/* notify.c: messages in the corner. shot.c: pictures of the screen */
extern int notify_new, notify_wanted; extern char user_name[]; void notify_draw(void); int notify_key(Key k); void notify_tick(void); int notify_get(int i, char *o, int n); void notify_open(int i); int c_notify(int c, char **v);
int shot_key(Key k); int c_screenshot(int c, char **v); int c_draw(int c, char **v); void flush_keys(void);
/* select.c */
void tab_key(Tab *t, Key k);
int select_key(Key k); int select_row(int y, int *x0, int *x1); void select_clear(void); void popup_draw(void); int cell_at(int x, int y);
int term_select(Key k); char *term_selected(void); void term_unselect(void); void term_paste(void); int ed_text_at(int x, int y); int ed_editing(void); char *ed_selected(void);
/* screen.c. Screens beside each other: side_on, in_other while something is drawn on one that the keys are not on; k: which of the others, k -1 the next one; DESK2: the number of an empty desk among the tabs */
extern int side_on, in_other, monitor_side, monitor_main, monitor_show; int side_tab(int k), side_terms(void); void side_focus(int k), side_glass(void), side_exchange(int k), side_paint(void (*f)(void)), side_black(void); int side_cross(int *x, int *y);
int monitor_at(int i, char *name, int *w, int *h, int *what, int *x, int *y, int *tab), monitor_use(int s), monitor_set(int s); void monitor_place(int i, int side, int j), monitor_push(int i, int side), monitor_first(int i), monitor_save(void); const char *monitor_side_word(void);
int pc_kind(void); const char *pc_word(void); int gpu_temp(void); void gpu_report(void); int monitor_rate(int w, int h); int board_read(void), board_full(int on), board_there(void); void board_show(void);      /* board.c */
void settings_save(void); int screen_init(void); void set_font(int h); void invalidate(void); void load_themes(void);
int mode_count(void); void mode_info(int i, int *w, int *h); int native_mode(void);
extern int font_choice; int font_next(int d); void zoom_tick(void); int kbd_ctrl(void); int gestures_wanted(void);
int page_zoom_show(double k, int x, int y); void page_zoom_done(void); int page_zoom_key(int d); int touchpad_save(const char *path); void canvas_set(Rect r); int is_picture(const char *name); const char *pic_show(Rect r, const char *path, const char *stamp); void pic_tick(void); int canvas_at(int x, int y); int canvas_shown(void); void canvas_place(int *x, int *y); void canvas_dirty(int y0, int y1);
/* page.c: web pages */
void page_tick(void); int page_scroll(int d); int page_busy(void); int page_select(Key k); char *page_selected(void); void page_unselect(void); extern int ev_x, ev_y, ev_sx, ev_sy;      /* where the last click or drag was, in pixels of the grid */
int pointer_pixel(int *x, int *y);
/* term.c */
void term_init(void); void con_write(const char *s, size_t n); 
int term_new(void), term_close(void), term_count(void);
/* tiles.c: windows as tiles, and workspaces */
void tiles_sync(void), tiles_draw(void), tiles_go(int s), tiles_step(int d), tiles_send(int s), tiles_arrow(int key, int carry), tiles_full(void), tiles_enter(void), tiles_home(void), tiles_close(void), tiles_mouse(int what, int x, int y, int px, int py), tiles_mark(void);
int tiles_command(int c, char **v), tiles_slide(void), tiles_count(void), tiles_state(int s), tiles_touch(int x, int y), tiles_wheel(Key k), tiles_grabbed(void), tiles_wall(int x, int y), tile_shown(int t, int here), tile_front(void); Rect tiles_area(void); extern int tile_on, tile_back; extern Rect tile_clip, tile_now;
void term_scroll(int d); void term_clear(void); char *read_line(const char *prompt); void capture(char **buf, size_t *n);
/* input.c */
void input_init(void); void flush_keys(void); int set_keymap(const char *n);
/* fs.c */
int fs_init(EFI_HANDLE dev); void abs_path(char *out, const char *p); int copy_tree(const char *from, const char *to, int quiet);
int copy_between(EFI_FILE *from, const char *src, EFI_FILE *to, const char *dst, int depth);
int write_file_raw(const char *path, const void *data, size_t len); int write_note(const char *path, const char *text);
extern EFI_FILE *root; EFI_FILE *open_root(EFI_HANDLE h); void fs_stat(void);
char *cfg_get(const char *text, const char *key, char *out, int n);
void settings_save(void); void settings_load(void);
/* compiler.c */
int cc_load(const char *path, const char *src);                 /* (re)load a live file */
int cc_run(const char *path, const char *src, int argc, char **argv);
int cc_kernel(const char *srcdir, const char *out);
int cc_load_all(const char *dir, int stop); int is_builtin(const char *path); void unregister(void *owner); void cc_unload(const char *path);
int cc_modules(char names[][64], int max);
extern char cc_errfile[256]; extern int cc_errline; extern char cc_errmsg[256];
extern void *cur_owner;
/* snap.c */
typedef struct { char name[32], parent[32], date[24], note[80], state[8]; u32 size, crc; int tries; } Snap;
int snap_list(Snap **out); int snap_read(const char *name, Snap *s); int snap_write(Snap *s);
int snap_create(const char *name, const char *note, const char *kernel, int fresh);
int copy_path(const char *from, const char *to);
int snap_update(const char *note); int snap_rollback(const char *name); int snap_default(char *out); int set_default(const char *name);
int src_diff(int print); void snap_confirm(void); int snap_delete(const char *name);
void snap_draw(Rect v); int snap_key(Key k);
/* editor.c */
void ed_draw(Rect v); int ed_key(Key k); int ed_open(const char *path); int ed_modified(void);
/* install.c */
void cmd_disks(void); int cmd_install(int argc, char **argv); int cmd_forgot(int, char **); int copy_between(EFI_FILE *from, const char *src, EFI_FILE *to, const char *dst, int depth); int medium_linux(EFI_FILE *from, EFI_FILE *to); EFI_FILE *file_open(const char *path, int write); EFI_FILE *open_root(EFI_HANDLE h); int cmd_upgrade(int argc, char **argv); void alias_load(void); void fw_load(void);
/* shell.c */
void shell_init(void); int complete_line(char *buf, int *len, int *pos, int n);
extern struct Cmd { const char *name, *help; CmdFn fn; void *owner; void *ctx; } cmds[160]; extern int ncmds;
void system_draw(Rect v); int system_key(Key k);
int handle_global_key(Key k);
void ui_init(void);
void close_all(void);
#endif
