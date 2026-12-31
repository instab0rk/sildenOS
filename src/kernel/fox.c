/* Firefox without a Linux: it runs as a program of lx.c, and this stands between it and the WEB tab (linux.c). All of this belongs to the main core.
 * The tab was made for the Linux of vm.c, and speaks to it in the words of a PC: keys and a pointer as Linux counts them (input-event-codes.h), and short lines of text. The web_...
 * functions are what it calls; they go to the virtual machine, or to what is here ("browser how direct | vm").
 *
 * Firefox lives in /home/.firefox: app (as Mozilla packs it, and as it updates itself), profile, and what else it puts in its home folder. Of the rest of /home it sees only the
 * downloads (lxfs.c), of the PC nothing. A small dbus-daemon runs beside it: through that a second "firefox <address>" finds the first one. */
#include "lx.h"
#undef ENOENT
#undef ERANGE
#include "vm.h"
#include "fox.h"
int fox_w, fox_h; extern u32 clip_count, clip_linux; static int direct = 1, up, installing_, frozen, asked_off; static u64 off_at, off_kill; static char ended[200], first_[400], more_[6][400], from_[400], sums_[300], tz_[60]; static u32 drawn0; static int nmore;      /* more_: addresses that wait until Firefox has a window and the one before is through */
void job_say(int j); extern volatile int fox_every; extern u32 wl_pictures;
size_t strcspn_(const char *s, const char *of) { size_t n = 0; while (s[n] && !strchr(of, s[n])) n++; return n; }
static const char APP[] = "/home/.firefox/app/firefox";
/* ---- what runs ---- */
static const char INSTALL[] =
    "fail() { echo \"@failed $*\"; exit 1; }; say() { echo \"@progress $*\"; }; H=/home/.firefox\n"
    "get() { curl -fsSL --connect-timeout 15 --retry 4 --retry-delay 2 --retry-all-errors \"$@\"; }\n"
    "from=${FROM:-\"https://download.mozilla.org/?product=firefox-latest-ssl&os=linux64&lang=en-US\"}; sums=${SUMS:-https://archive.mozilla.org/pub/firefox/releases}\n"
    "mkdir -p $H || fail \"/home cannot be written to\"; say 2 \"asking Mozilla for the newest version\"\n"
    "head=$(get -I -w '\\nurl %{url_effective}\\n' \"$from\" 2>/tmp/err) || fail \"Mozilla's server does not answer: $(tail -1 /tmp/err | cut -c1-120)\"\n"
    "url=$(sed -n 's/^url //p' <<<\"$head\" | tail -1); size=$(tr -d '\\r' <<<\"$head\" | sed -n 's/^[Cc]ontent-[Ll]ength: *//p' | tail -1); size=${size:-0}\n"
    "v=$(sed -n 's,.*/releases/\\([^/]*\\)/.*,\\1,p' <<<\"$url\"); name=${url##*/}; name=${name//%20/ }; f=$H/download.part\n"
    "[ -n \"$v\" ] || fail \"an unexpected answer from Mozilla ($url)\"\n"
    "rm -rf \"$f\" $H/app.new; mb=$((size / 1000000)); say 4 \"downloading Firefox $v\"\n"
    "get -o \"$f\" \"$url\" 2>/tmp/err & p=$!\n"
    "while kill -0 $p 2>/dev/null; do n=$(stat -c %s \"$f\" 2>/dev/null || echo 0); [ \"$size\" -gt 0 ] && say $((4 + n * 76 / size)) \"downloading Firefox $v, $((n / 1000000)) of $mb MB\"; sleep .5; done\n"
    "wait $p || fail \"the download stopped: $(tail -1 /tmp/err | cut -c1-120)\"; say 82 \"checking it\"\n"
    "want=$(get \"$sums/$v/SHA256SUMS\" 2>/dev/null | while read -r h n; do n=${n#\\*}; n=${n#./}; [ \"$n\" = \"linux-x86_64/en-US/$name\" ] && [ ${#h} = 64 ] && echo \"$h\"; done | head -1); have=$(sha256sum \"$f\" | cut -d' ' -f1)\n"
    "if [ -n \"$want\" ]; then [ \"$want\" = \"$have\" ] || { rm -f \"$f\"; fail \"the download is damaged (its checksum is wrong). Try again\"; }; echo \"checksum right\"; else echo \"no list of checksums for $v: relying on the encrypted connection\"; fi\n"
    "say 85 \"unpacking\"; mkdir -p $H/app.new; tar xf \"$f\" -C $H/app.new --strip-components=1 --no-same-owner --no-same-permissions 2>/tmp/err || fail \"it cannot be unpacked: $(tail -1 /tmp/err | cut -c1-120)\"\n"
    "rm -f \"$f\"; [ -e $H/app.new/firefox ] || fail \"there is no Firefox in it\"; rm -rf $H/app; mv $H/app.new $H/app || fail \"it cannot be put in its place\"; say 100 \"starting Firefox $v\"\n";
static const char START[] =
    "H=/home/.firefox; mkdir -p $H/profile $H/.config /home/downloads; printf 'XDG_DOWNLOAD_DIR=\"/home/downloads\"\\n' > $H/.config/user-dirs.dirs\n"
    "old=/run/old-firefox.img; if [ ! -e $H/app/firefox ] && [ -s $old ]; then t=$H/old; rm -rf $t; mkdir -p $t/p $t/c\n"      /* until 1.81 it had a disk of its own, for its virtual machine: from there, without the internet */
    "  echo '@progress 10 moving Firefox out of its virtual machine'; exec 9<>$old; e2fsck -y -E journal_only $old >/dev/null 2>&1; debugfs -n -c -R \"rdump /firefox $t\" $old >/dev/null 2>&1; echo '@progress 60 moving your bookmarks, passwords and sign-ins'\n"
    "  debugfs -n -c -R \"rdump /silden/.mozilla $t/p\" $old >/dev/null 2>&1; debugfs -n -c -R \"rdump /silden/.config $t/c\" $old >/dev/null 2>&1; p=; for i in $t/p/.mozilla/firefox/*/prefs.js $t/c/.config/mozilla/firefox/*/prefs.js; do [ -e \"$i\" ] && { [ -z \"$p\" ] || [ \"$i\" -nt \"$p/prefs.js\" ]; } && p=${i%/*}; done\n"
    "  if [ -n \"$p\" ] && [ ! -e $H/profile/prefs.js ]; then rm -rf \"$p\"/{lock,.parentlock,cache2,startupCache}; sed -i 's,/home/silden/sildenOS,/home,g' \"$p/prefs.js\"; rm -rf $H/profile; mv \"$p\" $H/profile; echo 'its profile came along'; fi\n"
    "  [ -e $t/firefox/firefox ] && [ -e $t/firefox/libxul.so ] && { rm -rf $H/app; mv $t/firefox $H/app; }; rm -rf $t; exec 9>&-; fi\n"
    "[ -e $H/app/firefox ] || { echo @missing; exit 0; }; [ -e $H/app/defaults/pref/sildenos.js ] || { printf '// sildenOS (the first line is never read): the wheel together with the Start key zooms smoothly, for two fingers that go apart\\ndefaultPref(\"mousewheel.with_meta.action\", 5);\\n' > $H/app/sildenos.cfg; printf 'pref(\"general.config.filename\", \"sildenos.cfg\");\\npref(\"general.config.obscure_value\", 0);\\n' > $H/app/defaults/pref/sildenos.js; }\n"
    "echo \"@firefox $(sed -n 's/^Version=//p' $H/app/application.ini | head -1)\"\n"
    "echo @at folders; dbus-daemon --session --address=unix:path=/run/user/1000/bus --nofork --nosyslog --nopidfile >/dev/null 2>&1 &\n"
    "for i in 1 2 3 4 5 6 7 8 9; do [ -S /run/user/1000/bus ] && break; sleep .05; done; echo @at messages\n"
    "pulseaudio -n --daemonize=no --use-pid-file=no --exit-idle-time=-1 --realtime=no --high-priority=no --log-level=error -L module-native-protocol-unix -L 'module-pipe-sink file=/dev/sound sink_name=sildenOS format=s16le rate=48000 channels=2' -L 'module-pipe-source file=/dev/mic source_name=sildenOSmic format=s16le rate=48000 channels=1' -L 'module-suspend-on-idle timeout=3' 2>&1 &\nexec $H/app/firefox --profile $H/profile \"$@\"\n";
static const char *env_[24]; static char e_from[420], e_sums[330];
static const char *const base[] = { "HOME=/home/.firefox", "TMPDIR=/tmp", "GDK_BACKEND=wayland", "MOZ_ENABLE_WAYLAND=1", "NO_AT_BRIDGE=1", "GTK_USE_PORTAL=0", "MOZ_CRASHREPORTER_DISABLE=1", "MOZ_DISABLE_AUTO_SAFE_MODE=1", "LIBGL_ALWAYS_SOFTWARE=1", "DBUS_SESSION_BUS_ADDRESS=unix:path=/run/user/1000/bus", "GSETTINGS_BACKEND=memory", "GVFS_DISABLE_FUSE=1", "GIO_USE_VFS=local", "XDG_RUNTIME_DIR=/run/user/1000", 0 };
static int start_(int j, const char *script, const char *arg, int view) {
    Job *q = &job[j]; char **a; int i, n = 0; free(q->path); if (q->argv) { for (i = 0; i < q->argc; i++) free(q->argv[i]); free(q->argv); } memset(q, 0, sizeof *q);
    a = calloc(6, 8); a[n++] = strdup("bash"); a[n++] = strdup("-c"); a[n++] = strdup(script); a[n++] = strdup("firefox"); if (arg && *arg) a[n++] = strdup(arg); q->argv = a; q->argc = n; q->path = strdup("/bin/bash"); q->env = env_; q->view = view; q->cols = 200; q->rows = 25; q->oflag = 5; q->cc[0] = 3; strcpy(q->cwd, "/home/.firefox"); q->eof = 1;
    for (i = 0; base[i]; i++) env_[i] = base[i]; snprintf(tz_, sizeof tz_, "TZ=%s", kbd_layout_no() ? "Europe/Oslo" : "UTC"); env_[i++] = tz_; if (from_[0]) snprintf(e_from, sizeof e_from, "FROM=%s", from_), env_[i++] = e_from; if (sums_[0]) snprintf(e_sums, sizeof e_sums, "SUMS=%s", sums_), env_[i++] = e_sums; env_[i] = 0;
    if (job_start(j)) return 1; snprintf(ended, sizeof ended, "%s", q->why[0] ? q->why : "no processor thread is free"); return 0;
}
void linux_said(const char *s); int linux_view(void);
static void lines(int j) { char l[500]; int n; for (n = 0; n < 60 && lx_line(j, l, sizeof l); n++) if (l[0] == '@') linux_said(l + 1); else if (l[0]) klog("firefox: %s\n", l); }
static void ev(int what, int a, int b, int c, int d) { u32 w = fox_ew; FoxEv *v = &fox_ev[w % FOXEV]; if (!up || w - fox_er >= FOXEV) return; v->what = what; v->a = a; v->b = b; v->c = c; v->d = d; fox_ew = w + 1; lx_wake(); }
/* ---- called by the tab ---- */
static int fx_begin(int w, int h, const char *extra, char *why, int n) {
    char *t = read_file("/system/linux/linux.cfg", 0), *a; int inst = strstr(extra, "install=1") != 0; ended[0] = 0; if (up) return 1; from_[0] = sums_[0] = 0; if (t) { if ((a = strstr(t, "from="))) snprintf(from_, sizeof from_, "%.*s", (int)strcspn_(a + 5, " \r\n"), a + 5); if ((a = strstr(t, "sums="))) snprintf(sums_, sizeof sums_, "%.*s", (int)strcspn_(a + 5, " \r\n"), a + 5); free(t); }
    if (exists("/system/linux/system.img") != 1) { snprintf(why, n, "/system/linux/system.img is not on this disk: start from the USB stick and type upgrade"); return 0; } if (!box_able(why, n)) return 0; if (sys.readonly) { snprintf(why, n, "This disk is read-only, so there is no place for Firefox"); return 0; }
    make_dir("/home/.firefox"); fox_w = w; fox_h = h; frozen = 0; asked_off = 0; off_at = off_kill = 0; drawn0 = fox_drawn; installing_ = inst && exists(APP) != 1; up = 1; linux_said("up");
    if (!start_(installing_ ? 2 : 1, installing_ ? INSTALL : START, installing_ ? 0 : first_, linux_view())) { snprintf(why, n, "%s", ended); up = 0; return 0; } first_[0] = 0; return 1;
}
static void fx_tick(void) {
    int j = installing_ ? 2 : 1; if (!up) return; lines(1); lines(2);
    if (fox_out.n) { if (is_png(fox_out.d, (int)fox_out.n)) { set_clip_image(fox_out.d, (int)fox_out.n); } else { if (strcmp(fox_out.d, clipboard())) set_clipboard(fox_out.d); free(fox_out.d); } clip_linux = clip_count; fox_out.d = 0; fox_out.n = 0; lx_wake(); }
    { static u64 since; if (!nmore || job[2].state != J_RUNS) since = 0; else if (!since) since = ticks_ms(); else if ((i64)(ticks_ms() - since) > 5000) klog("firefox: an address waits for the one before\n"), job_say(2), since = ticks_ms() + 60000; }
    if (nmore && !asked_off && !installing_ && fox_windows && job[1].state == J_RUNS && (job[2].state == J_FREE || job[2].state == J_DONE)) { start_(2, "exec /home/.firefox/app/firefox --profile /home/.firefox/profile --new-tab \"$1\"", more_[0], linux_view()); memmove(more_, more_ + 1, sizeof more_ - sizeof *more_); nmore--; }
    if (off_at && ticks_ms() - off_at > 8000 && !off_kill) off_kill = ticks_ms(), job[1].sig = 99, lx_wake();
    if (!job_over(j)) return; lines(j);
    if (installing_ && job[2].code == 0 && !off_at) { installing_ = 0; job[2].state = J_FREE; if (start_(1, START, first_, linux_view())) { first_[0] = 0; return; } }
    if (job[j].why[0]) snprintf(ended, sizeof ended, "%s", job[j].why); else if (job[j].code && !asked_off && !installing_) snprintf(ended, sizeof ended, job[j].code == -1000 ? "What runs Firefox has crashed (log shows more)" : "Firefox ended unexpectedly (%d)", job[j].code); klog("firefox: ended (%d)%s%s\n", job[j].code, ended[0] ? ", " : "", ended); job[j].state = J_FREE; up = 0; installing_ = 0; nmore = 0;
}
static void fx_say(const char *s) {
    if (!up) return; if (!strncmp(s, "open ", 5)) { char *to = job[1].state != J_RUNS && !first_[0] ? first_ : nmore < 6 ? more_[nmore++] : 0; if (to) snprintf(to, 400, "%.*s", (int)strcspn_(s + 5, "\n"), s + 5); else klog("firefox: too many addresses at once\n"); }
    else if (!strncmp(s, "clip", 4)) { int n; const u8 *d = clip_image(&n); if (fox_in.n) return; if (d) { snprintf(fox_in.mime, 40, "image/png"); if (!(fox_in.d = malloc(n))) return; memcpy(fox_in.d, d, n); fox_in.n = n; } else if (*clipboard()) { snprintf(fox_in.mime, 40, "text/plain;charset=utf-8"); fox_in.d = strdup(clipboard()); fox_in.n = (u32)strlen(clipboard()); } else return; ev(FE_CLIP, 0, 0, 0, 0); }
    else if (!strncmp(s, "off", 3)) { asked_off = 1; off_at = ticks_ms(); job[installing_ ? 2 : 1].sig = 15; lx_wake(); }
    else if (!strncmp(s, "report", 6)) { extern void lx_report(int show); extern int linux_asked(void); lx_report(linux_asked()); linux_said("report end"); }
}
/* as from a keyboard and a tablet: Linux's numbers */
static void fx_input(int dev, int type, int code, int val) {
    static int x, y, moved, zooms; if (!up) return; if (type == 1 && code == 125) zooms = val;
    if (type == 1) { if (code >= 0x110) { if (moved) ev(FE_MOVE, x, y, 0, 0), moved = 0; ev(FE_BUTTON, code, val, 0, 0); } else { if (code == 16 && val) asked_off = asked_off; ev(FE_KEY, code, val, 0, 0); } }
    else if (type == 3) { FoxPic *p = fox_pic; if (!p) return; if (code == 0) x = (int)(((i64)val * (p->w - 1) + 16383) / 32767); else y = (int)(((i64)val * (p->h - 1) + 16383) / 32767); moved = 1; }
    else if (type == 2 && code == 11) { if (moved) ev(FE_MOVE, x, y, 0, 0), moved = 0; ev(FE_WHEEL, -val, zooms ? 2 : val % 120 != 0, 0, 0); }      /* 2: as from a wheel with very small notches. Firefox does not zoom with two fingers that scroll */
    else if (type == 0 && moved) ev(FE_MOVE, x, y, 0, 0), moved = 0;
}
static int fx_screen(int *w, int *h) { FoxPic *p = fox_pic; if (!up || !p || (!fox_windows && !p->px)) { *w = *h = 0; return 0; } *w = p->w; *h = p->h; return 1; }
static u32 *fx_row(int y) { FoxPic *p = fox_pic; return up && p && p->px && y >= 0 && y < p->h ? p->px + (u64)y * p->w : 0; }
static int fx_news(int *y0, int *y1) { int r = 0; if (!up || fox_y0 >= fox_y1) return 0; while (xchg_(&fox_lock, 1)) pause_(); if (fox_y0 < fox_y1) *y0 = fox_y0, *y1 = fox_y1, r = 1; fox_y0 = fox_y1 = 0; xchg_(&fox_lock, 0); return r; }
/* ---- one or the other ---- */
int vm_row_(int); u32 *vm_row(int y); int vm_screen(int *w, int *h), vm_news(int *a, int *b), linux_begin(int w, int h, const char *extra, char *why, int n), vm_able(char *why, int n), vm_running(void), vm_frozen(void), linux_memory(void), vm_load(u64 *ms); const char *linux_ended(void); void vm_painted(int seen), vm_resize(int w, int h), vm_size_tick(void), vm_say(const char *s), vm_halt(void), vm_goodbye(void), vm_freeze(int on), vm_link(int on), vm_rest(int ms), linux_quit(void), vm_input(int dev, int type, int code, int val); extern int vm_every; extern u32 vm_frames; extern u64 vm_rx, lxnet_in;
/* seat_: for whom the web_... functions work just now (web_seat() in linux.c): 0 the WEB tab, 1 the STEAM tab, which always has the virtual machine */
extern int steam_on; int seat_, web_seat(int k); static int still_;
int web_direct(void) { return !seat_ && direct; } int web_how(int d) { if (up || (vm_running() && !steam_on)) return 0; direct = d; return 1; }
int web_on_(int k) { return k ? steam_on && vm_running() : up || (!steam_on && vm_running()); } int web_on(void) { return web_on_(seat_); } int web_running(void) { return up || vm_running(); }
static int fx(void) { return !seat_ && up; } static int vm_(void) { return steam_on == seat_; }      /* whom it goes to; neither: nothing runs there */
int web_still(void) { return fx() ? frozen : vm_() && vm_frozen(); } int web_awake(void) { return (up && !frozen) || (vm_running() && !vm_frozen()); }
static const char taken[] = "Steam has the virtual machine just now, and Firefox is set to run in one too (browser how direct changes that)";
int web_able(char *why, int n) { if (web_direct()) return box_able(why, n); if (!vm_()) { snprintf(why, n, "%s", taken); return 0; } return vm_able(why, n); }
int web_begin(int w, int h, const char *x, char *why, int n) { if (web_direct()) return fx_begin(w, h, x, why, n); if (!vm_()) { snprintf(why, n, "%s", taken); return 0; } return linux_begin(w, h, x, why, n); }
const char *web_ended(void) { return web_direct() ? ended : linux_ended(); } void web_say(const char *s) { if (fx()) fx_say(s); else if (vm_()) vm_say(s); }
void web_input_to(int k, int dev, int t, int c, int v) { if (!k && up) fx_input(dev, t, c, v); else if (steam_on == k) vm_input(dev, t, c, v); } void web_input(int dev, int t, int c, int v) { web_input_to(seat_, dev, t, c, v); }
int web_screen(int *w, int *h) { return fx() ? fx_screen(w, h) : vm_() && vm_screen(w, h); } u32 *web_row(int y) { return fx() ? fx_row(y) : vm_() ? vm_row(y) : 0; } int web_news(int *a, int *b) { return fx() ? fx_news(a, b) : vm_() && vm_news(a, b); }
u32 *fox_row(int y) { return up ? fx_row(y) : steam_on ? 0 : vm_row(y); } u32 *steam_row(int y) { return steam_on ? vm_row(y) : 0; }      /* for screen.c, on any thread */
void fm_shown(void); void web_painted(int seen) { if (fx()) fm_shown(); else if (vm_()) vm_painted(seen); } void web_link(int on) { if (fx()) lx_wake(); else if (vm_()) vm_link(on); }
void web_size_tick(void) { if (!seat_) { snd_main(1); if (up) fx_tick(); lx_idle(); } if (!fx() && vm_()) vm_size_tick(); }
void web_resize(int w, int h) { static u64 at; if (!fx()) { if (vm_()) vm_resize(w, h); return; } if (ticks_ms() - at < 200) return; at = ticks_ms(); fox_w = w; fox_h = h; ev(FE_SIZE, w, h, 0, 0); }
static void fx_freeze(int on) { frozen = on; fox_every = on ? 1000000 : 16667; lx_wake(); }
void web_freeze(int on) { if (fx()) fx_freeze(on); else if (vm_()) vm_freeze(on); }
/* both of them for a moment, for screen.c */
void web_pause(int on) { if (on) { still_ = (up && !frozen) | (vm_running() && !vm_frozen()) << 1; if (still_ & 1) fx_freeze(1); if (still_ & 2) vm_freeze(1); return; } if (still_ & 1 && up) fx_freeze(0); if (still_ & 2) vm_freeze(0); still_ = 0; }
void web_every(int us) { if (vm_()) vm_every = us; if (!seat_ && !frozen) fox_every = us; } u32 web_frames(void) { return fx() ? fox_drawn - drawn0 : vm_() ? vm_frames : 0; } u32 web_pictures(void) { return fox_drawn + vm_frames; } u64 web_rx(void) { return fx() ? lxnet_in : vm_() ? vm_rx : 0; }
static void fox_halt(void) { u64 t = ticks_ms(); int w; if (!up) return; w = web_seat(0); asked_off = 1; while (up && ticks_ms() - t < 5000) { job[1].sig = job[2].sig = 99; lx_wake(); smp_serve(); fx_tick(); lxnet_pump(); BS->Stall(500); } lx_disk(1); web_seat(w); }
static void fox_goodbye(void) { u64 t = ticks_ms(); int said = 0, w; if (!up) return; if (installing_ || !fox_windows) { fox_halt(); return; } w = web_seat(0); fx_freeze(0); set_status(C_TEXT, "Firefox is being closed ..."); redraw(); asked_off = 1; linux_quit(); while (up && ticks_ms() - t < 14000) { smp_serve(); fx_tick(); lxnet_pump(); if (!said && ticks_ms() - t > 5000) said = 1, fx_say("off"); BS->Stall(500); } if (up) fox_halt(); lx_disk(1); set_status(C_TEXT, "Ready"); web_seat(w); }
static void vm_bye(void) { int w = web_seat(steam_on); vm_goodbye(); web_seat(w); }
void seat_halt(void) { if (!seat_) fox_halt(); if (vm_()) vm_halt(); } void seat_goodbye(void) { if (!seat_) fox_goodbye(); if (vm_()) vm_bye(); }      /* only the one whose turn it is */
void web_halt(void) { fox_halt(); vm_halt(); } void web_goodbye(void) { fox_goodbye(); vm_bye(); }                  /* everything */
int web_memory(int k) { return !k && up ? (int)(pg_used() >> 8) : steam_on == k ? linux_memory() : 0; } int web_load(int k, u64 *ms) { extern int lx_load(u64 *ms); return !k && up ? lx_load(ms) : vm_load(ms); } int web_stands(int k) { return !k && up ? frozen : vm_frozen(); }
/* the main core has nothing to do for so long: until a helper wants something. vm_rest() wakes up for programs as well */
void vm_doze(volatile u32 *p, u32 seen); void cpuid2(u32 leaf, u32 sub, u32 *out);
void web_rest(int ms) { static int can = -1; static u32 seen; u32 c[4]; u64 end; if (vm_running() && !vm_frozen()) { if (lx_work == seen) vm_rest(ms); seen = lx_work; return; } end = rdtsc_() + tsc_ms() * ms; if (can < 0) { cpuid2(1, 0, c); can = (c[2] >> 3 & 1) && !(c[2] >> 31); } while (lx_work == seen && rdtsc_() < end) { if (can && rdtsc_() + tsc_ms() < end) vm_doze(&lx_work, seen); else BS->Stall(50); } seen = lx_work; }
