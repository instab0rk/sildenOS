/* The SYSTEM tab: an overview of the PC, and SETTINGS, everything that can be changed while it runs, sorted.
 * Every setting is changed with the command that the terminal has for it, and its value is asked from the part that it belongs to. So the two always
 * agree, and the command saves it. Another one: a line in set[], its value in value(). */
#include "kernel.h"
int mouse_get(int what); int touchpad_wanted(void); int kbd_own(void); int fan_policy(void); int lid_action(void); int power_mode(void); const char *cores_mode(void); int wifi_wanted(char *land, char *name); int firewall_on(void);
extern char user_name[]; int update_notify(void); const char *browser_get(int what); int user_have(int *minutes); int js_switch(int on); int battery(int *flags, int *minutes); int temperature(int *fan); void net_status(char *o, int n); extern int prompt_again; extern u32 term_out; int program_names(char names[][64], int max, int running);

enum { LOOK, SCREENS, MOUSE, KEYS, SOUND, POWER, NET, BROWSER, LOCK, START, NCAT };
static const char *const cat[] = { "Appearance", "Screens", "Mouse and touchpad", "Keyboard", "Sound", "Power and cooling", "Network and updates", "Browser", "User and lock", "Start with the PC" };
static const char *const word[] = { "appearance", "screens", "mouse", "keyboard", "sound", "power", "network", "browser", "lock", "start" };
enum { VOLUME, MUTE, BLIPS, JINGLE, THEME, WALL, BRIGHT, SIZE, RES, MONITOR, MSIDE, MMAIN, MWIN, TURN, TURNA, VIDEO, TOASTS, PTR, SPEED, PAD, GEST, SCROLL, SCRSPEED, FWMOUSE, LAYOUT, KDRIVER, PMODE, FAN, LID, CORES, WIFI, BTOOTH, BTWIN, WCONN, LAND, FIREW, NOTIFY, WEBTAB, FFBOOT, SHARE, JS, AFTER, PASSW, NAME, LOCKNOW, PROG };
/* opts: the words for the command, and shown: how they are called here (if that is something else). lo and hi: a number instead. ask: Enter does it, in the terminal */
typedef struct { int cat, id; const char *name, *cmd, *opts, *shown, *help; int lo, hi; } Set;
static const Set set[] = {
    { LOOK, THEME, "Theme", "theme %s", 0, 0, "The colors of everything. F12 takes the next one; E here opens themes.wren, where you can make your own" },
    { LOOK, WALL, "Wallpaper", "wallpaper %s", 0, 0, "Behind the terminals. Start+Shift+W takes the next one; your pictures go into /home/pictures/wallpapers" },
    { LOOK, SIZE, "Text size", "font %s", "auto|14|16|18|20|22|24|28|32|36|40|48", 0, "In pixels; auto fits it to the screen. Also Ctrl with + - and 0, or two fingers" },
    { LOOK, VIDEO, "Drawing", "video %s", "fast|safe", "fast|safe, through the firmware", "Safe is slower. Only for a screen that shows rubbish" },
    { LOOK, TOASTS, "Notifications", "notify %s", "on|off", "come up in the corner|only go into the list", "The list is in the menu of the clock. Warnings always come up" },
    { LOOK, BRIGHT, "Brightness", "brightness %s", 0, 0, "Of the screen, if the firmware of the PC offers it", 1, 100 },
    { SCREENS, MONITOR, "Monitor", "monitor %s", "beside|both|only|laptop", "beside the laptop|the same on every screen|only the monitor|only the laptop", "A second screen, at USB-C or HDMI. Also Start+M" },
    { SCREENS, MSIDE, "It stands", "monitor beside %s", "right|above|left|below", "to the right|above|to the left|below", "The pointer goes over to it there. In the picture a screen can be moved with the pointer or a finger" },
    { SCREENS, MMAIN, "Main screen", "monitor main %s", "laptop|monitor", "the laptop|the monitor", "The login page and the terminals come there first" },
    { SCREENS, MWIN, "In a window", "monitor window", 0, 0, "Enter opens this as a window; it also looks for a monitor that was plugged in later. Also Start+Shift+M" },
    { SCREENS, RES, "Resolution", 0, 0, 0, "Of the screen that this is on. Choose with the arrows, then press Enter. It goes back by itself if the screen stays dark" },
    { SCREENS, TURNA, "Turns by itself", "monitor turn auto %s", "on|off", 0, "The laptop's own picture, when it is folded into a tent or a tablet and back. By the sensors of the laptop; hardware shows what they say" },
    { SCREENS, TURN, "Upside down", "monitor turn %s", "on|off", 0, "The laptop's own screen, for standing it up like a tent or folding it. Touch turns with it. Also Start+T, and quick settings" },
    { SOUND, MUTE, "Sound", "volume %s", "on|mute", "on|off", "Of everything. Also the key for it on the laptop" },
    { SOUND, VOLUME, "Volume", "volume %s", 0, 0, "Also the keys for it on the laptop, and volume in the terminal", 0, 100 },
    { SOUND, BLIPS, "Notifications", "sound blips %s", "on|off", "make a sound|are silent", "The tone when a message comes up in the corner" },
    { SOUND, JINGLE, "Jingle", "sound jingle %s", "on|off", "plays when sildenOS starts|off", "Four seconds like from a synthesizer of the eighties" },
    { MOUSE, PTR, "Pointer", "mouse %s", "on|off", 0, "Off: no mouse, touchpad or touch at all. The keyboard brings it back" },
    { MOUSE, SPEED, "Pointer speed", "mouse speed %s", 0, 0, "How far the pointer goes, for the mouse and the touchpad", 1, 40 },
    { MOUSE, SCROLL, "Scroll direction", "mouse scroll %s", "natural|classic", "natural: the text follows the fingers|classic: the fingers move the window", "For two fingers on the touchpad" },
    { MOUSE, SCRSPEED, "Scroll speed", "mouse scroll %s", 0, 0, "For two fingers on the touchpad", 1, 40 },
    { MOUSE, GEST, "Gestures", "mouse gestures %s", "on|off", 0, "Two fingers scroll and pinch. Off: the touchpad is a simple mouse" },
    { MOUSE, PAD, "Touchpad", "mouse touchpad %s", "on|off", 0, "sildenOS's own touchpad driver" },
    { MOUSE, FWMOUSE, "Firmware's mice", "mouse firmware %s", "on|off", 0, "Mice that the PC's firmware drives, such as USB mice" },
    { KEYS, LAYOUT, "Layout", "keymap %s", "no|us", "Norwegian|US", "What the keys write" },
    { KEYS, KDRIVER, "Laptop keyboard", "keyboard %s", "own|firmware", "sildenOS's own driver|the firmware's driver", "The own driver knows every key of the layout and Start. For USB: keyboard usb own or firmware, in the terminal" },
    { POWER, PMODE, "Speed", "power %s", "auto|quiet|full", "auto: quick, but cool|quiet: cool and silent, slower|full: as fast as the heat allows", "What the processor may do" },
    { POWER, FAN, "Fan", "fan %s", "auto|max|firmware", "auto: extra cooling when hot|max: extra cooling all the time|only the laptop itself", "The laptop runs its fan by itself; sildenOS can ask for more" },
    { POWER, LID, "Closing the lid", "lid %s", "sleep|nothing", "saves everything and switches off|does nothing", "Opening it starts where you left off, if the firmware has Flip to Start on" },
    { POWER, CORES, "Processor threads", "cores %s", "all|cores|off", "all|one on every core|only the main core", "All is the fastest" },
    { NET, WIFI, "Wi-Fi", "wifi %s", "on|off", 0, "On joins the saved network by itself. Switching it on can take some seconds" },
    { NET, BTOOTH, "Bluetooth", "bluetooth %s", "on|off", 0, "For keyboards and mice. What is paired comes back by itself" },
    { NET, BTWIN, "Bluetooth devices", "bluetooth window", 0, 0, "Enter opens the window for pairing keyboards and mice. Also Start+K" },
    { NET, WCONN, "Choose a network", "!wifi connect", 0, 0, "Enter looks for networks and asks for the password, in the terminal" },
    { NET, LAND, "Wi-Fi country", "wifi country %s", "NO|SE|DK|FI|IS|DE|FR|NL|GB|US", "Norway|Sweden|Denmark|Finland|Iceland|Germany|France|Netherlands|United Kingdom|United States", "Every country has its own rules for channels and power. Another one: wifi country XX" },
    { NET, FIREW, "Firewall", "firewall %s", "on|off", "on|off until the next start", "What may pass: type firewall in the terminal" },
    { NET, NOTIFY, "Look for updates", "update notify %s", "on|off", "once a day|never", "Only says that there is a new version. update installs it" },
    { BROWSER, WEBTAB, "Browser (F5)", "browser %s", "firefox|silden", "Firefox|SildenWeb", "SildenWeb is small and starts at once; Firefox can do everything" },
    { BROWSER, FFBOOT, "Start Firefox with the PC", "browser boot %s", "on|off", 0, "It is ready sooner then, but takes memory" },
    { BROWSER, SHARE, "Firefox may use", "browser share %s", "home|downloads|off", "/home|only /home/downloads|none of your files", "Counts from the next start of Firefox" },
    { BROWSER, JS, "JavaScript in SildenWeb", "js %s", "on|off", 0, "From the next page on. Firefox has its own settings" },
    { LOCK, AFTER, "Lock by itself", "lock after %s", "off|1|2|5|10|15|30|60", "never|after 1 minute|after 2 minutes|after 5 minutes|after 10 minutes|after 15 minutes|after 30 minutes|after an hour", "When nobody uses the PC" },
    { LOCK, LOCKNOW, "Lock now", "lock", 0, 0, "Enter locks the PC. Also Start+L" },
    { LOCK, PASSW, "Password", "user password", 0, 0, "Enter opens the form" },
    { LOCK, NAME, "User name", "user name", 0, 0, "Enter opens the form" } };
#define NSET ((int)(sizeof set / sizeof *set))

static int page, cur_cat, row, top, want_res = -1; static char msg[160]; static int msg_col; static char prog[40][64], boots[40]; static int nprog;
static Rect r_over, r_set, r_cat, r_opt; static int less_x, more_x;                         /* for clicks */

static void programs(void) {                                       /* which ones there are, and which start with the PC */
    char *t = read_file("/silden/programs.cfg", 0), *q, *z; int i; nprog = sys.safemode ? 0 : program_names(prog, 40, 0); memset(boots, 0, sizeof boots);
    for (q = t; q && *q; q = z) { if ((z = strpbrk(q, "\r\n"))) *z++ = 0; else z = q + strlen(q); for (i = 0; i < nprog; i++) if (!stricmp(q, prog[i])) boots[i] = 1; } free(t);
}
static int rows(void) { int i, n = 0; if (cur_cat == START) return nprog; for (i = 0; i < NSET; i++) n += set[i].cat == cur_cat; return n; }
static Set at(int n) {
    static const Set none = { START, -1, "", 0, 0, 0, "" }; Set s = none; int i; static char c[100];
    if (cur_cat == START) { if (n < 0 || n >= nprog) return s; s.id = PROG; s.name = prog[n]; snprintf(c, sizeof c, "programs boot \"%s\" %%s", prog[n]); s.cmd = c; s.opts = "on|off"; s.shown = "starts with the PC|only when you open it"; s.help = "Programs in /home/programs"; s.lo = n; return s; }
    for (i = 0; i < NSET; i++) if (set[i].cat == cur_cat && !n--) return set[i]; return s;
}
static int number(const Set *s) { return s->hi > 0; }
static char *part(const char *l, int n, char *o, int max) { const char *e; o[0] = 0; while (l && n--) if ((l = strchr(l, '|'))) l++; if (!l) return o; e = strchr(l, '|'); snprintf(o, max, "%.*s", e ? (int)(e - l) : (int)strlen(l), l); return o; }
static int parts(const char *l) { int n = 1; while ((l = strchr(l, '|'))) l++, n++; return n; }

/* the word for the command that is in force now. 0: not on this PC or in this start, and out says why */
static int value(const Set *s, char *o) {
    static const char *const onoff[] = { "off", "on" }; char land[8], name[40]; int m; const char *p; strcpy(o, "");
    switch (s->id) {
        case VOLUME: case MUTE: case BLIPS: case JINGLE: if (sys.safemode || sys.installer) break; { int q, v = audio_volume(&q); if (v < 0) { snprintf(o, 78, "%s", audio_why()); return 0; } if (s->id == VOLUME) sprintf(o, "%d", v); else strcpy(o, s->id == MUTE ? q ? "mute" : "on" : onoff[s->id == JINGLE ? audio_jingles() : audio_blips()]); } return 1;
        case THEME: strcpy(o, sys.theme); return 1; case WALL: if (sys.safemode || sys.installer) break; snprintf(o, 40, "%s", wall_name()); return 1; case BRIGHT: if ((m = light_get()) < 0) { strcpy(o, "the firmware does not offer it"); return 0; } sprintf(o, "%d", m); return 1; case SIZE: if (font_choice) sprintf(o, "%d", font_choice); else strcpy(o, "auto"); return 1; case RES: sprintf(o, "%dx%d", sys.xres, sys.yres); return 1; case MONITOR: { const char *monitor_get(void); if (!monitor_get()) { strcpy(o, "there is only one screen"); return 0; } strcpy(o, monitor_get()); return 1; } case MWIN: if (sys.safemode || sys.installer) break; strcpy(o, "Enter opens"); return 1; case MSIDE: case MMAIN: { const char *monitor_get(void); if (!monitor_get()) { strcpy(o, "there is only one screen"); return 0; } if (monitor_show != 3) { strcpy(o, "for screens beside each other"); return 0; } strcpy(o, s->id == MSIDE ? monitor_side_word() : monitor_main ? "monitor" : "laptop"); return 1; } case TURNA: { extern int fold_auto; strcpy(o, onoff[fold_auto != 0]); return 1; } case TURN: { extern int screen_turned; strcpy(o, onoff[screen_turned != 0]); return 1; } case VIDEO: strcpy(o, video_direct ? "fast" : "safe"); return 1;
        case TOASTS: strcpy(o, onoff[notify_wanted]); return 1;
        case PTR: strcpy(o, onoff[mouse_get(0)]); return 1; case SPEED: sprintf(o, "%d", mouse_get(1)); return 1; case SCROLL: strcpy(o, mouse_get(2) ? "natural" : "classic"); return 1; case SCRSPEED: sprintf(o, "%d", mouse_get(3)); return 1;
        case GEST: strcpy(o, onoff[mouse_get(4)]); return 1; case FWMOUSE: strcpy(o, onoff[mouse_get(5)]); return 1; case PAD: if (sys.safemode || sys.installer) break; strcpy(o, onoff[touchpad_wanted()]); return 1;
        case LAYOUT: strcpy(o, sys.keymap); return 1; case KDRIVER: strcpy(o, kbd_own() ? "own" : "firmware"); return 1;
        case PMODE: if (sys.safemode || sys.installer) break; m = power_mode(); strcpy(o, m == 0 ? "quiet" : m == 2 ? "full" : "auto"); return 1; case FAN: if (sys.safemode || sys.installer) break; m = fan_policy(); strcpy(o, m == 2 ? "max" : m ? "auto" : "firmware"); return 1;
        case LID: if (sys.safemode || sys.installer) break; strcpy(o, lid_action() ? "sleep" : "nothing"); return 1; case CORES: if (sys.safemode || sys.installer) break; strcpy(o, cores_mode()); return 1;
        case BTOOTH: case BTWIN: if (sys.safemode || sys.installer) break; if ((m = bt_wanted(o)) < 0 && s->id == BTOOTH) return 0; strcpy(o, s->id == BTWIN ? "Enter opens" : onoff[m]); return 1;
        case WIFI: case WCONN: case LAND: if (sys.safemode || sys.installer) break; if ((m = wifi_wanted(land, name)) < 0) { strcpy(o, "no Wi-Fi card that sildenOS knows"); return 0; } if (s->id == LAND) strcpy(o, land); else if (s->id == WIFI) strcpy(o, onoff[m]); else strcpy(o, name[0] ? name : "not connected"); return 1;
        case FIREW: strcpy(o, onoff[firewall_on()]); return 1; case NOTIFY: if (sys.safemode || sys.installer) break; strcpy(o, onoff[update_notify()]); return 1;
        case WEBTAB: case FFBOOT: case SHARE: if (sys.safemode || sys.installer) break; if (!(p = browser_get(s->id - WEBTAB))) { strcpy(o, "Firefox is not on this disk"); return 0; } strcpy(o, p); return 1; case JS: strcpy(o, onoff[js_switch(-1)]); return 1;
        case AFTER: case NAME: case LOCKNOW: if (!user_have(&m)) { strcpy(o, "there is no password yet"); return 0; } if (s->id == AFTER) { if (m) sprintf(o, "%d", m); else strcpy(o, "off"); } else if (s->id == NAME) snprintf(o, 40, "%s", user_name); return 1;
        case PASSW: if (sys.installer) break; strcpy(o, user_have(&m) ? "change it" : "make one"); return 1; case PROG: strcpy(o, onoff[(int)boots[s->lo]]); return 1;
    }
    strcpy(o, "not in this start"); return 0;
}
/* how that is called for people */
static const char *shown(const Set *s, char *v, char *o) {
    int i, n; char t[80]; if (s->opts && s->shown) for (n = parts(s->opts), i = 0; i < n; i++) if (!strcmp(part(s->opts, i, t, 80), v)) return part(s->shown, i, o, 80);
    if (s->id == SIZE) { if (font_choice) sprintf(o, "%d", sys.fh); else sprintf(o, "auto (%d)", sys.fh); return o; } return v;
}

/* ---- changing ---- */
static void say(int c, const char *f, ...) { va_list ap; va_start(ap, f); vsnprintf(msg, sizeof msg, f, ap); va_end(ap); msg_col = c; }
/* does the command, and keeps the one line of its answer that matters: what went wrong, or that something waits for a restart */
static void does(const char *c) {
    char *t = 0, *p, *z, *last = ""; size_t n; int r; char tab[16]; strcpy(tab, sys.tabs[sys.tab].name); msg[0] = 0; capture(0, 0); r = run_command(c); capture(&t, &n); klog("settings: %s: %d\n", c, r); go_tab(tab);
    for (p = t; p && *p; p = z) { if ((z = strchr(p, '\n'))) *z++ = 0; else z = p + strlen(p); while (*p == ' ') p++; if (*p && strncmp(p, "usage", 5)) last = p; if (*p && !r && (strstr(p, "estart") || strstr(p, "next start") || strstr(p, "Read-only"))) say(C_GW, "%.150s", p); }
    if (r) say(C_BAD, "%.150s", *last ? last : "That did not work"); free(t); if (cur_cat == START) programs();
}
void setting_do(const char *c, const char *name) { char o[160]; int k; strcpy(o, msg); k = msg_col; does(c); if (msg[0]) set_status(msg_col, "%s", msg); else set_status(C_TEXT, "%s", name); strcpy(msg, o); msg_col = k; }      /* from the menus of the top bar (menu.c) */
static void in_terminal(const char *c) { u32 o = term_out; go_tab("TERMINAL"); redraw(); printf("\n" T_SUB "> %s" T_TEXT "\n", c); run_command(c); if (term_out != o) prompt_again = 1; }
static int res_ok(int i, int *w, int *h) { int k, a, b; mode_info(i, w, h); if (!*w) return 0; for (k = 0; k < i; k++) { mode_info(k, &a, &b); if (a == *w && b == *h) return 0; } return 1; }
static int res_now(void) { int i, w, h; for (i = 0; i < mode_count(); i++) if (res_ok(i, &w, &h) && w == sys.xres && h == sys.yres) return i; return 0; }
static void res_use(void) {                                        /* back again after 10 seconds, if nobody can see it */
    int w, h, ow = sys.xres, oh = sys.yres; u64 t; Key k; if (want_res < 0 || !res_ok(want_res, &w, &h) || (w == ow && h == oh)) { want_res = -1; say(C_SUB, "Choose another one with the arrows first"); return; } want_res = -1;
    if (!set_resolution(w, h)) { say(C_BAD, "This screen or its firmware does not offer %dx%d", w, h); return; }
    for (t = ticks_ms(); ticks_ms() - t < 10000; ) { say(C_HI, "Keep %dx%d? Press Y or Enter. It goes back in %d", w, h, 10 - (int)((ticks_ms() - t) / 1000)); redraw(); k = getkey(500); if (k.ch == 'y' || k.ch == 'Y' || k.ch == '\n') { settings_save(); klog("settings: resolution %dx%d\n", w, h); say(C_OK, "Saved: %dx%d", w, h); return; } if (k.key == K_ESC || k.ch == 'n' || k.ch == 'N') break; }
    set_resolution(ow, oh); say(C_TEXT, "Went back to %dx%d", ow, oh);
}
static void change_(Set s, int d) {
    char v[80], t[80], c[200]; int i, n; if (s.id < 0) return; if (!value(&s, v)) { say(C_GW, "%s", v); return; } msg[0] = 0;
    if (s.id == RES) { int w, h; i = want_res < 0 ? res_now() : want_res; for (n = 0; n < mode_count(); n++) { i = (i + d + mode_count()) % mode_count(); if (res_ok(i, &w, &h)) break; } want_res = i; return; }
    if (s.id == THEME) { n = theme_count(); for (i = 0; i < n && strcmp(theme_name(i), v); i++); if (!n) return; snprintf(t, sizeof t, "%s", theme_name(i == n ? 0 : (i + d + n) % n)); }
    else if (s.id == WALL) strcpy(t, d > 0 ? "next" : "back"); else if (s.id == BRIGHT) { i = atoi(v) + d * 5; sprintf(t, "%d", i < 1 ? 1 : i > 100 ? 100 : i); } else if (s.id == VOLUME) { i = atoi(v) + d * 5; sprintf(t, "%d", i < 0 ? 0 : i > 100 ? 100 : i); } else if (number(&s)) { i = atoi(v) + d; if (i < s.lo || i > s.hi) return; sprintf(t, "%d", i); }
    else if (s.opts) { n = parts(s.opts); for (i = 0; i < n && strcmp(part(s.opts, i, t, 80), v); i++); if (i == n) i = d > 0 ? -1 : n; do { i = (i + d + n) % n; part(s.opts, i, t, 80); } while (s.id == SIZE && atoi(t) && sys.xres / (atoi(t) / 2) < 86); }      /* all tab names need 86 columns */
    else return;
    if (s.id == WIFI || s.id == BTOOTH || s.id == CORES || s.id == KDRIVER || s.id == WEBTAB) { say(C_SUB, "One moment ..."); redraw(); }
    snprintf(c, sizeof c, s.cmd, t); does(c);
}
static void change(int d) { change_(at(row), d); }
static void enter(void) {
    Set s = at(row); char v[80]; int m; if (s.id < 0) return; if (s.id == RES) { res_use(); return; } if (number(&s)) return; if (s.opts || s.id == THEME || s.id == WALL) { change(1); return; } if (!value(&s, v)) { say(C_GW, "%s", v); return; }
    if (s.cmd[0] == '!') in_terminal(s.cmd + 1); else does(s.id == PASSW && !user_have(&m) ? "user new" : s.cmd);
}
static void go_cat(int c) { cur_cat = (c + NCAT) % NCAT; row = top = 0; want_res = -1; msg[0] = 0; if (cur_cat == START) programs(); }
void settings_open(int c) { go_tab("SYSTEM"); page = 1; if (c >= 0) go_cat(c); else if (cur_cat == START) programs(); }
int c_settings(int c, char **v) {
    int i, n = 0; if (c < 2) { settings_open(-1); return 0; } while (v[1][n]) n++; if (!strcmp(v[1], "overview")) { go_tab("SYSTEM"); page = 0; return 0; }
    for (i = 0; i < NCAT; i++) if (!strnicmp(v[1], word[i], n)) { settings_open(i); return 0; } printf("usage: settings ["); for (i = 0; i < NCAT; i++) printf("%s%s", i ? " | " : "", word[i]); printf("]\n"); return 1;
}

/* ---- for quick settings (quick.c): number i of the short list. -1: there are no more, 0: not on this PC. num and most: a number; onoff: 0 or 1, else -1 ---- */
static const int quick[] = { MUTE, VOLUME, BRIGHT, TURN, WIFI, BTOOTH, THEME, WALL, SIZE, PMODE, FAN, TOASTS, FIREW };
static int quick_at(int i, Set *s) { int k; if (i >= (int)(sizeof quick / sizeof *quick)) return -1; for (k = 0; k < NSET && set[k].id != quick[i]; k++); *s = set[k]; return 1; }
int quick_get(int i, char *name, char *val, int *num, int *most, int *onoff) {
    Set s; char v[80], o[160]; const char *q; if (quick_at(i, &s) < 0) return -1; if (!value(&s, v)) return 0; snprintf(name, 60, "%s", s.name); q = shown(&s, v, o); snprintf(val, 100, "%s", q); if (s.id != WALL && strchr(val, ':')) *strchr(val, ':') = 0; *num = atoi(v); *most = number(&s) ? s.hi : 0; *onoff = s.opts && (!strcmp(s.opts, "on|off") || s.id == MUTE) ? !strcmp(v, "on") : -1; return 1;
}
void quick_change(int i, int d) { Set s; char o[160]; int k = msg_col; if (quick_at(i, &s) < 0) return; strcpy(o, msg); change_(s, d); if (msg[0]) set_status(msg_col, "%s", msg); strcpy(msg, o); msg_col = k; }

/* ---- drawing ---- */
static void line(int x, int *y, const char *n, const char *f, ...) { char t[200]; va_list ap; va_start(ap, f); vsnprintf(t, sizeof t, f, ap); va_end(ap); text(x, (*y)++, C_TEXT, C_BACK, T_SUB "%-11s" T_TEXT "%s", n, t); }
static void overview(Rect v) {
    int x = v.x + 2, y = v.y + 3, p, f, m, fan; char s[60]; u64 up = ticks_ms() / 60000;
    line(x, &y, "SYSTEM", "%s %s, snapshot %s%s", OS_NAME, OS_VERSION, sys.snapshot, sys.safemode ? " (safe mode)" : ""); line(x, &y, "RUNNING", "%d:%02d hours", (int)(up / 60), (int)(up % 60)); y++;
    line(x, &y, "PROCESSOR", "%.60s", sys.cpu); line(x, &y, "LOAD", "%d%% now, %d of %d threads busy", cpu_usage(), sys.busy, sys.cpus); p = temperature(&fan); if (p >= 0) { line(x, &y, "HEAT", fan >= 0 ? "%d\xc2\xb0""C, fan %d turns a minute" : "%d\xc2\xb0""C", p, fan); }
    line(x, &y, "MEMORY", "%d MB, %d MB in use by sildenOS", (int)(sys.mem_total >> 20), (int)(mem_used() >> 20)); line(x, &y, "DISK", "%d MB free of %d MB%s", (int)(sys.disk_free >> 20), (int)(sys.disk_total >> 20), sys.readonly ? ", read-only" : ""); y++;
    line(x, &y, "SCREEN", "%dx%d, %dx%d characters, theme %s", sys.xres, sys.yres, sys.cols, sys.rows, sys.theme); net_status(s, sizeof s); line(x, &y, "NETWORK", "%s", s); p = battery(&f, &m); if (p >= 0) line(x, &y, "BATTERY", "%d%%, %s", p, f & 1 ? "charging" : f & 4 ? "on battery" : "on mains"); line(x, &y, "FIRMWARE", "%.60s", sys.firmware);
    if (y + 1 < v.y + v.h) text(x, y + 1, C_SUB, C_BACK, "Enter or Tab opens SETTINGS: mouse, themes, power and the rest");
}
static void settings(Rect v) {
    int i, n = rows(), x = v.x + 2, y = v.y + 3, ox = x + 24, vx = ox + 28, end = v.x + v.w - 2, room = v.y + v.h - 5 - y, narrow = v.w < 84; char a[80], b[80]; if (narrow) ox = x + 21, vx = ox + 20; if (room < 1) room = 1;
    if (row >= n) row = n ? n - 1 : 0; if (row < top) top = row; if (row >= top + room) top = row - room + 1; r_cat = rect(x, y, ox - x - 1, NCAT); r_opt = rect(ox, y, end - ox, n - top < room ? n - top : room); less_x = vx; more_x = -1;
    for (i = 0; i < NCAT && y + i < v.y + v.h; i++) { int on = i == cur_cat; fill(rect(x, y + i, ox - x - 2, 1), ' ', C_TEXT, on ? C_TEXT : C_BACK); text(x + 1, y + i, on ? C_BACK : C_TEXT, on ? C_TEXT : C_BACK, "%s", cat[i]); }
    for (i = 0; i < NCAT || i < room; i++) if (y + i < v.y + v.h) put(ox - 1, y + i, 0x2502, C_LINE, C_BACK);
    for (i = top; i < n && i < top + room; i++) {
        Set s = at(i); int on = i == row, bg = on ? C_INPUT : C_BACK, yy = y + i - top, ok = value(&s, a), k = 0, e; const char *t = ok ? shown(&s, a, b) : a; fill(rect(ox, yy, end - ox, 1), ' ', C_TEXT, bg);
        text(ox + 1, yy, on ? C_HI : C_TEXT, bg, "%.*s", vx - ox - 2, s.name); if (s.id == RES && want_res >= 0) { int w, h; mode_info(want_res, &w, &h); sprintf(b, "%dx%d", w, h); t = b; k = 1; }
        if (ok && s.id == LOCKNOW) t = "Enter"; e = text(vx + 2, yy, !ok ? C_SUB : on ? C_HI : C_GW, bg, "%.*s", end - vx - 4 > 0 ? end - vx - 4 : 0, t);
        if (ok && number(&s) && end - vx > 32) { int q = atoi(a) * 20 / s.hi, j; for (j = 0; j < 20; j++) put(vx + 5 + (s.hi > 99) + j, yy, j < q || !j ? 0x2588 : 0x2591, on ? C_HI : C_GW, bg); e = vx + 25 + (s.hi > 99); }
        if (k) e = text(e, yy, C_SUB, bg, "  Enter uses it"); if (on && ok && (s.opts || s.id == THEME || s.id == WALL || s.id == RES || number(&s))) { put(vx, yy, 0x25C4, C_HI, bg); put(e + 1, yy, 0x25BA, C_HI, bg); more_x = e + 1; }
    }
    if (!n) text(ox + 1, y, C_SUB, C_BACK, "There are no programs in /home/programs");
    { Set s = at(row); int hy = v.y + v.h - 4; if (hy > y + NCAT - 1) { text(x, hy, C_SUB, C_BACK, "%.*s", end - x, s.help); if (msg[0]) text(x, hy + 1, msg_col, C_BACK, "%.*s", end - x, msg); } else if (msg[0]) text(ox + 1, v.y + v.h - 2, msg_col, C_BACK, "%.*s", end - ox - 1, msg); }
    if (cur_cat == SCREENS) { int py = y + (n > NCAT ? n : NCAT) + 1, ph = v.y + v.h - 5 - py; if (ph > 12) ph = 12; if (ph < 5) { py = y + n + 1; ph = v.y + v.h - 5 - py; } if (ph >= 5) mon_picture(rect(ox + 1, py, end - ox - 2 < 80 ? end - ox - 2 : 80, ph), C_BACK); }
    if (cur_cat == LOOK && y + n + 3 + 4 < v.y + v.h - 5) { static const char *const c[] = { "Back", "Node", "Text", "Sub", "Line", "Inet", "Gw", "Pc", "Ok", "Unk", "Bad", "Hi", "Input" }; int k, cx = ox + 1, cy = y + n + 2; for (k = 0; k < C_COUNT; k++) { if (cx + 14 > end) cx = ox + 1, cy++; if (cy >= v.y + v.h - 5) break; put(cx, cy, 0x2588, k, C_BACK); put(cx + 1, cy, 0x2588, k, C_BACK); text(cx + 3, cy, C_SUB, C_BACK, "%s", c[k]); cx += 11; } }
    text(x, v.y + v.h - 1, C_SUB, C_BACK, narrow ? "\xe2\x86\x91\xe2\x86\x93 choose  \xe2\x86\x90\xe2\x86\x92 change  Tab next group" : "\xe2\x86\x91\xe2\x86\x93 choose   \xe2\x86\x90\xe2\x86\x92 change   Tab the next group   Esc overview");
}
void system_draw(Rect v) {
    int x = v.x + 2, e; fill(v, ' ', C_TEXT, C_BACK); e = text(x, v.y + 1, page ? C_TEXT : C_BACK, page ? C_BACK : C_TEXT, " OVERVIEW "); r_over = rect(x, v.y + 1, e - x, 1); x = e + 1; e = text(x, v.y + 1, page ? C_BACK : C_TEXT, page ? C_TEXT : C_BACK, " SETTINGS "); r_set = rect(x, v.y + 1, e - x, 1);
    if (page) settings(v); else overview(v);
}

/* ---- keys and clicks ---- */
static int in(Rect r) { return sys.mx >= r.x && sys.mx < r.x + r.w && sys.my >= r.y && sys.my < r.y + r.h; }
int system_key(Key k) {
    int n; if (k.ctrl || k.alt || k.logo) return 0;
    if (k.key == K_CLICK || k.key == K_DCLICK) {
        if (in(r_over)) { page = 0; return 1; } if (in(r_set)) { settings_open(-1); return 1; } if (!page) return 0; if (in(r_cat)) { go_cat(sys.my - r_cat.y); return 1; } if (!in(r_opt)) return 0;
        n = top + sys.my - r_opt.y; if (n != row) { row = n; want_res = -1; msg[0] = 0; return 1; } if (sys.mx >= less_x - 1 && sys.mx <= less_x + 1) change(-1); else if (more_x > 0 && sys.mx >= more_x - 1 && sys.mx <= more_x + 1) change(1); else if (sys.mx > less_x) enter(); return 1;
    }
    if (!page) { if (k.ch == '\n' || k.ch == 9 || k.ch == 's' || k.ch == 'S') { settings_open(-1); return 1; } return 0; }
    if (k.ch == 'e' || k.ch == 'E') { ed_open("/src/config/themes.wren"); go_tab("EDITOR"); return 1; }
    n = rows();
    if (k.key == K_UP) { want_res = -1; msg[0] = 0; if (row) row--; else { go_cat(cur_cat - 1); n = rows(); row = n ? n - 1 : 0; } return 1; }
    if (k.key == K_DOWN) { want_res = -1; msg[0] = 0; if (row < n - 1) row++; else go_cat(cur_cat + 1); return 1; }
    if (k.key == K_WHEELUP || k.key == K_WHEELDOWN) { if (k.key == K_WHEELUP ? row > 0 : row < n - 1) row += k.key == K_WHEELUP ? -1 : 1, want_res = -1, msg[0] = 0; return 1; }
    if (k.key == K_LEFT || k.ch == '-') { change(-1); return 1; } if (k.key == K_RIGHT || k.ch == '+') { change(1); return 1; } if (k.ch == 9) { go_cat(cur_cat + (k.shift ? -1 : 1)); return 1; }
    if (k.ch == '\n' || k.ch == ' ') { enter(); return 1; } if (k.key == K_ESC) { page = 0; return 1; } return 0;
}
