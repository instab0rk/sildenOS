/* What can be changed while the PC runs, and what it is now. Every setting is changed with the command that the terminal has for it, and its value is asked from
 * the part that it belongs to: so the two always agree, and the command saves it. The page SETTINGS and quick settings are /src/live/settings.wren. */
#include "kernel.h"
int mouse_get(int what); int touchpad_wanted(void); int kbd_own(void); int fan_policy(void); int lid_action(void); int power_mode(void); const char *cores_mode(void); int wifi_wanted(char *land, char *name); int firewall_on(void);
extern char user_name[]; int update_notify(void); const char *browser_get(int what); int user_have(int *minutes); int js_switch(int on); int battery(int *flags, int *minutes); int temperature(int *fan); void net_status(char *o, int n); extern int prompt_again; extern u32 term_out; int program_names(char names[][64], int max, int running);

enum { VOLUME, SOUND, OUTPUT, DEVS, BLIPS, JINGLE, THEME, WALL, BRIGHT, SIZE, RES, LETTERS, SCANL, TOPBAR, MONITOR, MSIDE, MMAIN, MWIN, MAUTO, TURN, TURNA, VIDEO, TOASTS, PTR, SPEED, PAD, GEST, FOLLOW, SCROLL, SCRSPEED, FWMOUSE, LAYOUT, KDRIVER, PMODE, FAN, LID, CORES, SWAP, WIFI, BTOOTH, BTWIN, WCONN, LAND, FIREW, NOTIFY, WEBTAB, FFBOOT, STBOOT, DCBOOT, SHARE, JS, AFTER, PASSW, NAME, LOCKNOW, KEYS, FPRINT, CLAUDE_, CLWIN, CLBOOT, NAMES };
static const char *const names[] = { "volume", "sound", "output", "devices", "blips", "jingle", "theme", "wallpaper", "brightness", "size", "resolution", "letters", "scanlines", "topbar", "monitor", "side", "main", "monitor-window", "monitor-auto", "turn", "turn-auto", "video", "toasts", "pointer", "speed", "touchpad", "gestures", "follow", "scroll", "scroll-speed", "firmware-mice", "layout", "keyboard", "power", "fan", "lid", "cores", "swap", "wifi", "bluetooth", "bluetooth-window", "wifi-choose", "country", "firewall", "updates", "browser", "firefox-boot", "steam-boot", "discord-boot", "share", "js", "lock-after", "password", "name", "lock-now", "keys", "fingerprint", "claude", "claude-window", "claude-boot" };
static char msg[160]; static int msg_col;

/* the word for the command that is in force now. 0: not on this PC or in this start, and out says why */
int setting_get(const char *what, char *o) {
    int id; for (id = 0; id < NAMES && strcmp(names[id], what); id++);
    static const char *const onoff[] = { "off", "on" }; char land[8], name[40]; int m; const char *p; strcpy(o, "");
    switch (id) {
        case VOLUME: case SOUND: case BLIPS: case JINGLE: if (sys.safemode || sys.installer) break; { int q, v = audio_volume(&q); if (v < 0) { snprintf(o, 78, "%s", audio_why()); return 0; } if (id == VOLUME) sprintf(o, "%d", v); else strcpy(o, id == SOUND ? q ? "mute" : "on" : onoff[id == JINGLE ? audio_jingles() : audio_blips()]); } return 1;
        case OUTPUT: if (sys.safemode || sys.installer) break; { const char *audio_choice(void); strcpy(o, audio_choice()); } return 1; case DEVS: if (sys.safemode || sys.installer) break; strcpy(o, "Enter opens"); return 1;
        case THEME: strcpy(o, sys.theme); return 1; case WALL: if (sys.safemode || sys.installer) break; snprintf(o, 40, "%s", wall_name()); return 1; case BRIGHT: if ((m = light_get()) < 0) { strcpy(o, "the firmware does not offer it"); return 0; } sprintf(o, "%d", m); return 1; case SIZE: if (font_choice) sprintf(o, "%d", font_choice); else strcpy(o, "auto"); return 1; case RES: sprintf(o, "%dx%d", sys.xres, sys.yres); return 1; case MONITOR: { const char *monitor_get(void); if (!monitor_get()) { strcpy(o, "there is only one screen"); return 0; } strcpy(o, monitor_get()); return 1; } case MWIN: if (sys.safemode || sys.installer) break; strcpy(o, "Enter opens"); return 1; case MSIDE: case MMAIN: { const char *monitor_get(void); if (!monitor_get()) { strcpy(o, "there is only one screen"); return 0; } if (monitor_show != 3) { strcpy(o, "for screens beside each other"); return 0; } strcpy(o, id == MSIDE ? monitor_side_word() : monitor_main ? "monitor" : "laptop"); return 1; } case MAUTO: { extern int monitor_auto; if (sys.safemode || sys.installer) break; strcpy(o, onoff[monitor_auto]); return 1; } case TURNA: { extern int fold_auto; strcpy(o, onoff[fold_auto != 0]); return 1; } case TURN: { int screen_up(int i); strcpy(o, onoff[screen_up(-1)]); return 1; } case VIDEO: strcpy(o, video_direct ? "fast" : "safe"); return 1;
        case LETTERS: { const char *letters_word(void), *s; int letters_on(void); s = strrchr(letters_word(), '/'); snprintf(o, 40, "%s", !letters_on() ? "pixel" : s ? s + 1 : letters_word()); return 1; } case TOPBAR: { extern int bar_mid; strcpy(o, bar_mid ? "centered" : "edges"); return 1; } case SCANL: { extern int scan_wish; strcpy(o, onoff[scan_wish]); return 1; }
        case TOASTS: strcpy(o, onoff[notify_wanted]); return 1;
        case PTR: strcpy(o, onoff[mouse_get(0)]); return 1; case SPEED: sprintf(o, "%d", mouse_get(1)); return 1; case SCROLL: strcpy(o, mouse_get(2) ? "natural" : "classic"); return 1; case SCRSPEED: sprintf(o, "%d", mouse_get(3)); return 1;
        case FOLLOW: strcpy(o, onoff[mouse_get(6)]); return 1; case GEST: strcpy(o, onoff[mouse_get(4)]); return 1; case FWMOUSE: strcpy(o, onoff[mouse_get(5)]); return 1; case PAD: if (sys.safemode || sys.installer) break; strcpy(o, onoff[touchpad_wanted()]); return 1;
        case LAYOUT: strcpy(o, sys.keymap); return 1; case KDRIVER: strcpy(o, kbd_own() ? "own" : "firmware"); return 1;
        case PMODE: if (sys.safemode || sys.installer) break; m = power_mode(); strcpy(o, m == 0 ? "quiet" : m == 2 ? "full" : "auto"); return 1; case FAN: if (sys.safemode || sys.installer) break; m = fan_policy(); strcpy(o, m == 2 ? "max" : m ? "auto" : "firmware"); return 1;
        case LID: if (sys.safemode || sys.installer) break; strcpy(o, lid_action() ? "sleep" : "nothing"); return 1; case CORES: if (sys.safemode || sys.installer) break; strcpy(o, cores_mode()); return 1; case SWAP: { const char *swap_get(void); extern EFI_FILE *home_root; if (sys.safemode || sys.installer) break; if (!home_root) { strcpy(o, "needs /home on STDfs: stdfs setup"); return 0; } strcpy(o, swap_get()); return 1; }
        case KEYS: if (sys.safemode || sys.installer) break; strcpy(o, "Enter opens"); return 1;
        case BTOOTH: case BTWIN: if (sys.safemode || sys.installer) break; if ((m = bt_wanted(o)) < 0 && id == BTOOTH) return 0; strcpy(o, id == BTWIN ? "Enter opens" : onoff[m]); return 1;
        case WIFI: case WCONN: case LAND: if (sys.safemode || sys.installer) break; if ((m = wifi_wanted(land, name)) < 0) { strcpy(o, "no Wi-Fi card that sildenOS knows"); return 0; } if (id == LAND) strcpy(o, land); else if (id == WIFI) strcpy(o, onoff[m]); else strcpy(o, name[0] ? name : "not connected"); return 1;
        case FIREW: strcpy(o, onoff[firewall_on()]); return 1; case NOTIFY: if (sys.safemode || sys.installer) break; strcpy(o, onoff[update_notify()]); return 1;
        case STBOOT: case DCBOOT: { int big_boot(int k); if (sys.safemode || sys.installer) break; if ((m = big_boot(id == STBOOT ? 1 : 2)) < 0) { strcpy(o, "not installed"); return 0; } strcpy(o, onoff[m]); return 1; }
        case WEBTAB: case FFBOOT: case SHARE: if (sys.safemode || sys.installer) break; if (!(p = browser_get(id == SHARE ? 2 : id - WEBTAB))) { strcpy(o, "Firefox is not on this disk"); return 0; } strcpy(o, p); return 1; case JS: strcpy(o, onoff[js_switch(-1)]); return 1;
        case AFTER: case NAME: case LOCKNOW: if (!user_have(&m)) { strcpy(o, "there is no password yet"); return 0; } if (id == AFTER) { if (m) sprintf(o, "%d", m); else strcpy(o, "off"); } else if (id == NAME) snprintf(o, 40, "%s", user_name); return 1;
        case CLBOOT: if (sys.safemode || sys.installer) break; if (exists("/home/.claude-code/claude") != 1) { strcpy(o, "claude, in the terminal, fetches it"); return 0; } strcpy(o, onoff[exists("/system/claude-boot.cfg") == 1]); return 1;
        case CLAUDE_: case CLWIN: { int claude_state(const char **w, const char **more, const char **at, int *on, int *secs); const char *w, *q; int secs; if (sys.safemode || sys.installer) break; if (id == CLWIN) { strcpy(o, "Enter opens"); return 1; } if (exists("/home/.claude-code/claude") != 1) { strcpy(o, "claude connect, in the terminal"); return 0; } claude_state(&w, &q, &q, &m, &secs); strcpy(o, onoff[m]); return 1; }
        case FPRINT: { extern int fp_seen; int fp_fingers(void); int k = sys.installer ? 0 : fp_fingers(); if (!k && !fp_seen) break; if (!user_have(&m)) { strcpy(o, "there is no password yet"); return 0; } if (k) sprintf(o, "%d finger%s kept", k, k > 1 ? "s" : ""); else strcpy(o, "add one"); return 1; }
        case PASSW: if (sys.installer) break; strcpy(o, user_have(&m) ? "change it" : "make one"); return 1;
    }
    strcpy(o, "not in this start"); return 0;
}
/* ---- changing ---- */
static void say(int c, const char *f, ...) { va_list ap; va_start(ap, f); vsnprintf(msg, sizeof msg, f, ap); va_end(ap); msg_col = c; }
/* does the command, and keeps the one line of its answer that matters: what went wrong, or that something waits for a restart */
static void does(const char *c) {
    char *t = 0, *p, *z, *last = ""; size_t n; int r; char tab[16]; strcpy(tab, sys.tabs[sys.tab].name); msg[0] = 0; capture(0, 0); r = run_command(c); capture(&t, &n); klog("settings: %s: %d\n", c, r); go_tab(tab);
    for (p = t; p && *p; p = z) { if ((z = strchr(p, '\n'))) *z++ = 0; else z = p + strlen(p); while (*p == ' ') p++; if (*p && strncmp(p, "usage", 5)) last = p; if (*p && !r && (strstr(p, "estart") || strstr(p, "next start") || strstr(p, "Read-only"))) say(C_GW, "%.150s", p); }
    if (r) say(C_BAD, "%.150s", *last ? last : "That did not work"); free(t);
}
/* name: what to say on the bottom line when it worked; 0: the page SETTINGS asks for the answer itself */
void setting_do(const char *c, const char *name) { does(c); if (!name) return; if (msg[0]) set_status(msg_col, "%s", msg); else set_status(C_TEXT, "%s", name); msg[0] = 0; }
int setting_answer(char *o) { if (!msg[0]) return -1; strcpy(o, msg); msg[0] = 0; return msg_col; }

/* ---- the tab: /src/live/settings.wren draws it. Without it (safe mode, the installer) this is all ---- */
static void *page; void system_set(void *ref) { page = ref; } void system_forget(void *owner) { if (page && wren_owner(page) == owner) page = 0; }
void system_draw(Rect v) {
    char s[60]; int y = v.y + 2, x = v.x + 2; if (page && wren_draw(page, v)) return; page = 0; fill(v, ' ', C_TEXT, C_BACK); net_status(s, sizeof s);
    text(x, y, C_HI, C_BACK, "%s %s" T_TEXT "  snapshot %s%s", OS_NAME, OS_VERSION, sys.snapshot, sys.safemode ? " (safe mode)" : ""); text(x, y + 1, C_TEXT, C_BACK, "%.60s, %d MB, network: %s", sys.cpu, (int)(sys.mem_total >> 20), s);
    text(x, y + 3, C_SUB, C_BACK, sys.safemode || sys.installer ? "The settings are not loaded in this start. The terminal has a command for each: help" : "The page SETTINGS is not loaded: look at /src/live/settings.wren, or type fix");
}
int system_key(Key k) { int r; if (!page || k.ctrl || k.alt || k.logo) return 0; r = wren_key(page, k); if (r < 0) { page = 0; set_status(C_BAD, "The page SETTINGS stopped after an error"); return 1; } win_after(); return r; }
