/* The devices of this PC, sorted by what they are for, how each of them is, and a switch where that is safe: the command devices, and the window DEVICES (/src/live/devices.wren).
 * What is switched off stays off after a restart: /system/devices.cfg has a line for each. Safe mode and the installer do not read that file, so nobody can lock themselves out.
 * Some devices have had a switch for long (Wi-Fi, Bluetooth, touchpad, screens, drives); then the same command is used here, and that one remembers it. */
#include "kernel.h"
#include "usb.h"
enum { OUT, IN, TOOTH, NET, KEYB, SCREEN, CAMERA, DRIVE, USB, KINDS }; static const char *const kinds[] = { "SOUND OUT", "SOUND IN", "BLUETOOTH", "NETWORK", "KEYBOARD, MOUSE, TOUCH", "SCREENS", "CAMERA", "DRIVES", "OTHER THINGS ON USB" };
typedef struct { int kind, sw, use; char id[48], name[48], state[80]; } Dev; static Dev dev[72]; static int ndev; static u64 made;      /* sw: 0 has no switch, 1 on, 2 off. use: 1 the sound can go there, 2 it goes there */
int mic_use(int way), mic_state(void), mic_choose(const char *id, char *say); void mic_again(void); int audio_way(int i, char *id, char *name, int *what), audio_choose(const char *id, char *say); void audio_reopen(void), audio_look(void); int bt_device(int i, char *name, char *id, int *kind), bt_switch(int i, int on), bt_mic_state(const char *id), bt_mic_switch(const char *id, int on); int kbd_own(void); extern int kbd_mute, touch_off; const char *kbd_aux_name(void);
int usbhid_at(int i, EFI_HANDLE *h, int *vid, int *pid, int *mouse), usb_group(EFI_HANDLE h); void usbhid_off(int i, int off); int usb_each(int i, int *vid, int *pid, u32 *what, char *name); int touchpad_wanted(void), touchscreen_there(void), touchpad_there(void); int wifi_wanted(char *land, char *name), testlink_state(void); void net_again(void); int net_wired(char *o, int n); int air_kind(int i);
int monitor_at(int i, char *name, int *w, int *h, int *what, int *x, int *y, int *tab); int drives_all(int i, char *name, char *what, u64 *size, int *how, char *id);

/* ---- what is switched off ---- */
static const char CFG[] = "/system/devices.cfg"; static struct { char id[48], name[48]; int really; } offs[32]; static int noffs = -1, loose;      /* really: also when it is the only keyboard. loose: there is no other keyboard now, so those count again */
static int plain(void) { return sys.safemode || sys.installer; }
static void load(void) {
    char *t, *p, *e, *s; if (noffs >= 0) return; noffs = 0; if (plain() || !(t = read_file(CFG, 0))) return;
    for (p = t; *p && noffs < 32; p = e) { int r = !strncmp(p, "really=", 7); e = strchr(p, '\n'); if (e) *e++ = 0; else e = p + strlen(p); if (!r && strncmp(p, "off=", 4)) continue; p += r ? 7 : 4; if ((s = strchr(p, ' '))) *s++ = 0; if (!*p || strlen(p) > 47) continue; strcpy(offs[noffs].id, p); snprintf(offs[noffs].name, 48, "%s", s && *s ? s : p); offs[noffs++].really = r; } free(t);
}
static int off_at(const char *id) { int i; load(); for (i = 0; i < noffs; i++) if (!strcmp(offs[i].id, id)) return i; return -1; }
int device_off(const char *id) { return !plain() && off_at(id) >= 0; }
static int keys_off(const char *id) { int i = plain() ? -1 : off_at(id); return i >= 0 && (offs[i].really || !loose); }
static int save(void) { char b[32 * 110]; int i, n = 0; b[0] = 0; for (i = 0; i < noffs; i++) n += sprintf(b + n, "%s=%s %s\n", offs[i].really ? "really" : "off", offs[i].id, offs[i].name); return write_file(CFG, b, n); }
static int mark(const char *id, const char *name, int on, int really) {      /* 0: cannot be kept */
    int i = off_at(id); if (on) { if (i >= 0) offs[i] = offs[--noffs]; } else { if (i < 0) { if (noffs == 32) return 0; i = noffs++; } snprintf(offs[i].id, 48, "%s", id); snprintf(offs[i].name, 48, "%s", name); offs[i].really = really; } return sys.readonly || save();
}

/* ---- keyboards and touch: they are left alone rather than stopped, so they are back at once ---- */
/* the name of the device that part i belongs to: usb:maker:model:k when there are keys on it, otherwise :m. Two of the same model count as one */
static int part_of(int i, char *id, int *group) { EFI_HANDLE h, hh; int v, p, m, k, j, vv, pp, mm; if (!usbhid_at(i, &h, &v, &p, &m)) return 0; *group = usb_group(h); k = !m; for (j = 0; usbhid_at(j, &hh, &vv, &pp, &mm); j++) if (!mm && *group >= 0 && usb_group(hh) == *group) k = 1; sprintf(id, "usb:%04x:%04x:%c", v, p, k ? 'k' : 'm'); return 1 + k; }
/* the receiver of a mouse says that it is a keyboard too. It counts as one when somebody has typed on it: otherwise a keyboard that was switched off would stay so when it is the last one */
int usbhid_typed(int i); static int real_(int i, int group) { EFI_HANDLE h; int j, v, p, m; if (usbhid_typed(i)) return 1; for (j = 0; usbhid_at(j, &h, &v, &p, &m); j++) if (m && group >= 0 && usb_group(h) == group) return 0; return 1; }
static int keyboards(const char *but, int built_in) {               /* how many others type now */
    int i, g, k, n = built_in && kbd_own() && !device_off("keyboard"); char id[48]; for (i = 0; (k = part_of(i, id, &g)); i++) if (k == 2 && strcmp(id, but) && !device_off(id) && real_(i, g)) n++;
    for (i = ON_USB; i < ON_USB + ON_AIR; i++) if (air_kind(i) & 1) n++; return n;
}
static void apply(void) {
    int i, k, g, v, p; u32 w; char s[48], id[48]; usb_each(0, &v, &p, &w, s); loose = !keyboards("", 1); kbd_mute = keys_off("keyboard"); touch_off = device_off("touchscreen"); for (i = 0; (k = part_of(i, id, &g)); i++) usbhid_off(i, k == 2 ? keys_off(id) : device_off(id));
}
void devices_tick(void) { static u64 at; if (plain() || (at && ticks_ms() - at < 700)) return; at = ticks_ms(); load(); if (noffs || kbd_mute) apply(); }

/* ---- the list ---- */
static Dev *add(int kind, const char *id, const char *name, int sw, const char *f, ...) { va_list ap; Dev *d = &dev[ndev]; if (ndev == 72) return d - 1; ndev++; memset(d, 0, sizeof *d); d->kind = kind; d->sw = sw; snprintf(d->id, 48, "%s", id); snprintf(d->name, 48, "%s", name); va_start(ap, f); vsnprintf(d->state, 80, f, ap); va_end(ap); return d; }
static int have(const char *id) { int i; for (i = 0; i < ndev; i++) if (!strcmp(dev[i].id, id)) return 1; return 0; }
static void size_say(char *o, u64 n) { if (n >= 10000000000ULL) sprintf(o, "%d GB", (int)(n / 1000000000)); else sprintf(o, "%d MB", (int)(n / 1000000)); }
static int usb_list(void *a) {
    static const char *const cls[] = { 0, "sound", "a modem or phone", "keyboard, mouse or the like", 0, "a game controller", "a camera or phone", "a printer", "a drive", "a hub", "a modem or phone", "a card reader", 0, "security", 0, "a camera" }; int i, v, p, k, j, g; u32 w; char name[48], id[48], s[48];
    for (i = 0; usb_each(i, &v, &p, &w, name); i++) {
        const char *what = "nothing in sildenOS uses it"; int key = 0, mouse = 0; for (j = 0; (k = part_of(j, s, &g)); j++) if (g == i) { if (k == 2) key = 1; else mouse = 1; strcpy(id, s); }
        if (key || mouse) { if (have(id)) continue; int o = device_off(id); add(KEYB, id, name[0] ? name : key ? "keyboard" : "mouse", 1 + o, "%s on USB%s", key ? "keyboard" : "mouse", !o ? "" : key && !keys_off(id) ? ", used until there is another" : ", switched off"); continue; }
        sprintf(id, "usb:%04x:%04x", v, p); if (have(id)) continue; for (k = 15; k > 0 && !(w >> k & 1 && k < 16 && cls[k]); k--); if (w >> 14 & 1) k = 14; if (w >> 30 & 1) continue;      /* the Bluetooth chip has its own place */
        if (k == 14) { add(CAMERA, id, name[0] ? name : "camera", 0, "off: nothing in sildenOS can use a camera"); continue; } if (k == 8) what = "see DRIVES"; if (k == 9) what = "passes on what is plugged in there"; if (k == 2 || k == 10) what = ""; if (k == 3) what = "sildenOS leaves it to the firmware";
        if (!name[0]) sprintf(name, "%04x:%04x", v, p); add(USB, id, name, 0, "%s%s%s", k && cls[k] ? cls[k] : "", k && cls[k] && *what ? ", " : "", what);
    } return 1;
}
static void survey(int again) {
    char id[48], n[64], s[64], z[24]; int i, j, k, w, h, x, y, t, mon; u64 size; Dev *d; if (!again && made && ticks_ms() - made < 1500) return; ndev = 0; load();
    for (i = 0; audio_way(i, id, n, &w); i++) if (w & 1) { int o = device_off(id), can = !(w & 16); d = add(OUT, id, n, !can || !strcmp(id, "air") ? 0 : 1 + o, "%s", o ? "switched off" : !can ? w & 8 ? "a monitor is there; sildenOS cannot play over it yet" : "sildenOS cannot play over it yet" : w & 4 ? w & 32 ? "the sound goes here, as you chose" : "the sound goes here" : w & 8 ? "something is plugged in" : ""); d->use = o || !can ? 0 : w & 4 ? 2 : 1; }
    for (i = 0; audio_way(i, id, n, &w); i++) if (w & 2) { int o = device_off(id), can = !(w & 16), u = !o && can && mic_use(i); d = add(IN, id, n, !can ? 0 : 1 + o, "%s", o ? "switched off" : !can ? "sildenOS cannot listen there" : u ? mic_state() == 1 ? "something listens now" : "used when a program wants to listen, off until then" : w & 8 ? "something is plugged in" : w & 64 ? "nothing is plugged in" : ""); d->use = o || !can ? 0 : u ? 2 : 1; }
    for (i = 0; (w = bt_device(i, n, id, &k)); i++) if (w & 4) { sprintf(s, "mic:%s", id + 3); snprintf(z, sizeof z, "%s", n); sprintf(n, "%s, microphone", z); k = bt_mic_state(id + 3); add(IN, s, n, k && k != 4 ? 1 : 2, !k ? "off, so the headphones keep their good sound" : k == 4 ? "they have none that sildenOS knows" : k == 5 ? "it does not get ready: log bluetooth" : k == 3 ? "listening: the sound is that of a call meanwhile" : "on, and rests until a program listens"); }
    if ((j = bt_wanted(s)) >= 0) { BtView v; bt_view(&v); add(TOOTH, "bluetooth", v.chip[0] ? v.chip : "Bluetooth", 2 - (j != 0), "%s", !j ? "switched off" : v.up ? "works" : v.why[0] ? v.why : "rests until something is paired"); }
    for (i = 0; (w = bt_device(i, n, id, &k)); i++) add(TOOTH, id, n, 1 + (w >> 3 & 1), "%s%s", k == 1 ? "keyboard, " : k == 2 ? "mouse, " : k == 3 ? "keyboard and mouse, " : k == 4 ? "headphones, " : "", w & 8 ? "switched off" : w & 2 ? "connected" : "not there now");
    if ((j = wifi_wanted(s, n)) >= 0) { add(NET, "wifi", "Wi-Fi", 2 - (j != 0), "%s%s", !j ? "switched off" : n[0] ? "connected: " : "not connected", j ? n : ""); } k = net_wired(n, sizeof n); i = device_off("cable"); if (k || i) add(NET, "cable", k ? n : "network cable", 1 + i, "%s", i ? "switched off" : net_online() ? "connected" : "no connection");
    if (kbd_own()) { i = device_off("keyboard"); add(KEYB, "keyboard", pc_kind() == 2 ? "keyboard on the PS/2 port" : "the built-in keyboard", 1 + i, "%s", !i ? "works" : kbd_mute ? "switched off" : "used until there is another"); }
    if (touchpad_there()) { i = !touchpad_wanted(); add(KEYB, "touchpad", "touchpad", 1 + i, "%s", i ? "switched off" : "works"); } if (touchscreen_there() || device_off("touchscreen")) { i = device_off("touchscreen"); add(KEYB, "touchscreen", "touch on the screen", 1 + i, "%s", i ? "switched off" : "works"); }
    guarded(usb_list, 0, "the list of USB devices");
    for (mon = 0; monitor_at(mon, n, &w, &h, &t, &x, &y, &k); mon++); for (i = 0; i < mon && monitor_at(i, n, &w, &h, &t, &x, &y, &k); i++) { sprintf(id, "screen:%d", i + 1); add(SCREEN, id, n, mon != 2 ? 0 : t & 8 ? 1 : 2, "%dx%d%s", w, h, mon == 1 ? ", the only screen" : !(t & 8) ? ", dark" : t & 2 ? ", the main screen" : ""); }
    for (i = 0; drives_all(i, n, s, &size, &k, id); i++) { char q[60]; size_say(z, size); if (k == 0) { add(DRIVE, "disk", "the disk of sildenOS", 0, "%s%ssildenOS runs from it", size ? z : "", size ? ", " : ""); continue; } sprintf(q, "drive:%s", id); add(DRIVE, q, n[0] ? n : "(no name)", k == 3 ? 2 : 1, "%s, %s%s", z, s, k == 1 ? ", on USB: off lets you pull it out" : k == 2 ? ", in /drives" : ", not in /drives"); }
    for (i = 0; i < noffs; i++) if (!have(offs[i].id)) add(!strncmp(offs[i].id, "sound:", 6) ? OUT : KEYB, offs[i].id, offs[i].name, 2, "switched off, not there now");
    { Dev v; for (i = 1; i < ndev; i++) for (j = i; j && dev[j].kind < dev[j - 1].kind; j--) v = dev[j], dev[j] = dev[j - 1], dev[j - 1] = v; } made = ticks_ms();
}
static Dev *dev_of(const char *a) { int i; if (isdigit((u8)a[0]) && strlen(a) < 3) { i = atoi(a) - 1; return i >= 0 && i < ndev ? &dev[i] : 0; } for (i = 0; i < ndev; i++) if (!strcmp(dev[i].id, a) || !stricmp(dev[i].name, a)) return &dev[i]; return 0; }

/* ---- the switch ---- */
/* what somebody should know before it is switched off; 0: nothing */
static const char *warns(Dev *d) {
    int v, i, on, k, link = testlink_state() != 0; char n[64], id[48]; if (d->sw != 1) return 0;
    if (!strcmp(d->id, "keyboard") || !strncmp(d->id, "usb:", 4)) { if (d->id[0] == 'u' && d->id[14] != 'k') return 0; return keyboards(d->id, d->id[0] == 'u') ? 0 : "It is the only keyboard. Without it only the pointer is left. Safe mode has it again"; }
    if (!strncmp(d->id, "bt:", 3) || !strcmp(d->id, "bluetooth")) { for (i = 0, on = 0; (k = bt_device(i, n, id, &v)); i++) if (k & 2 && v & 1 && v < 4 && (d->id[1] == 'l' || !strcmp(id, d->id))) on = 1; if (!on) return 0; for (i = ON_USB, k = 0; i < ON_USB + ON_AIR; i++) k += air_kind(i) & 1; return keyboards("", 1) - (d->id[1] == 'l' ? k : 1) > 0 ? 0 : "The only keyboard is connected with it. Safe mode does not start Bluetooth, but the PC's own keyboard works there"; }
    if (!strcmp(d->id, "wifi") || !strcmp(d->id, "cable")) { if (!net_online()) return 0; on = net_wired(n, sizeof n); if ((d->id[0] == 'c') != on) return 0; if (link) return "The test link runs over it: the other PC loses this one"; return 0; }
    return 0;
}
/* 1: done, otherwise say has the reason */
static int set(Dev *d, int on, int sure, char *say) {
    char c[80]; int i, k, r; char n[64], id[48]; Dev x = *d; strcpy(say, ""); if (plain()) { strcpy(say, "in this start everything stays on"); return 0; }
    if (!strncmp(x.id, "mic:", 4)) { if (!bt_mic_switch(x.id + 4, on)) { strcpy(say, "these headphones are not paired"); return 0; } mic_again(); if (on) strcpy(say, "While a program listens, the headphones sound like a telephone; after that good again."); return 1; }
    if (!x.sw) { sprintf(say, "%s", x.kind == SCREEN ? "it is the only screen, or there are more than two: Start+Shift+M" : x.kind == DRIVE ? "sildenOS runs from it" : x.kind == IN || x.kind == CAMERA ? "nothing uses it, so there is nothing to switch" : "there is no switch for it"); return 0; } if (on == (x.sw == 1)) return 1;
    klog("devices: %s (%s) is switched %s\n", x.name, x.id, on ? "on" : "off"); c[0] = 0;
    if (!strcmp(x.id, "bluetooth")) sprintf(c, "bluetooth %s", on ? "on" : "off"); else if (!strcmp(x.id, "wifi")) sprintf(c, "wifi %s", on ? "on" : "off"); else if (!strcmp(x.id, "touchpad")) sprintf(c, "mouse touchpad %s", on ? "on" : "off");
    else if (!strncmp(x.id, "screen:", 7)) sprintf(c, "monitor %s", on ? "beside" : x.id[7] == '1' ? "only" : "laptop"); else if (!strncmp(x.id, "drive:", 6)) { if (x.id[6] == '/') { const char *e = drive_eject(x.id + 7); if (e) snprintf(say, 120, "%s", e); return !e; } sprintf(c, "drives %s %s", on ? "add" : "remove", x.id + 6); }
    if (c[0]) { char *t = 0, *q, *z; size_t m; capture(0, 0); r = run_command(c); capture(&t, &m); if (r && t) { for (q = t; (z = strchr(q, '\n')) && z[1]; q = z + 1); for (i = 0; *q && *q != '\n' && i < 118; q++) if ((u8)*q >= ' ') say[i++] = *q; say[i] = 0; if (!i) strcpy(say, "that did not work"); } free(t); return !r; }
    if (!strncmp(x.id, "bt:", 3)) { for (i = 0; (k = bt_device(i, n, id, &r)); i++) if (!strcmp(id, x.id)) return bt_switch(i, on); strcpy(say, "it is not paired any more"); return 0; }
    if (!mark(x.id, x.name, on, sure)) { strcpy(say, "it cannot be saved"); return 0; } if (!strncmp(x.id, "sound:", 6)) { if (x.kind == IN) mic_again(); else audio_reopen(); } else if (!strcmp(x.id, "cable")) net_again(); else apply(); return 1;
}
/* for the window: device i. 0: no more */
int device_get(int i, const char **kind, const char **id, const char **name, const char **state, int *sw, int *use, const char **warn) { Dev *d; const char *w; if (!i) { audio_look(); survey(0); } if (i < 0 || i >= ndev) return 0; d = &dev[i]; *kind = kinds[d->kind]; *id = d->id; *name = d->name; *state = d->state; *sw = d->sw; *use = d->use; w = warns(d); *warn = w ? w : ""; return 1; }

static int c_devices(int c, char **v) {                              /* devices [on | off | use <number | name>] */
    int i, was = -1, on = c > 1 && !strcmp(v[1], "on"), use = c > 1 && !strcmp(v[1], "use"), sure = 0; char a[100], say[160]; Dev *d; const char *w;
    if (c > 1 && !strcmp(v[1], "window")) { win_open("devices", 0); return 0; } if (c > 1 && !on && !use && strcmp(v[1], "off")) { printf("usage: devices [on <number> | off <number> | use <number> | window]\n"); return 1; }
    if (c > 1) {
        if (c < 3) { printf("Which one? The numbers: " T_HI "devices" T_TEXT "\n"); return 1; } survey(0); if (c > 3 && !strcmp(v[c - 1], "sure")) sure = 1, c--; a[0] = 0; for (i = 2; i < c && strlen(a) + strlen(v[i]) < 98; i++) { if (i > 2) strcat(a, " "); strcat(a, v[i]); }
        if (!(d = dev_of(a))) { survey(1); d = isdigit((u8)a[0]) && strlen(a) < 3 ? 0 : dev_of(a); } if (!d) { printf("There is no device %s. The numbers: " T_HI "devices" T_TEXT "\n", a); return 1; }
        if (use) { if (!d->use) { printf("The sound cannot go there.\n"); return 1; } strcpy(a, d->name); if (d->kind == IN) { if (!mic_choose(d->id, say)) { printf(T_BAD "%s" T_TEXT "\n", say); return 1; } printf("Programs listen with: " T_HI "%s" T_TEXT "\n", a); made = 0; return 0; } if (!audio_choose(d->id, say)) { printf(T_BAD "%s" T_TEXT "\n", say); return 1; } printf("The sound goes to: " T_HI "%s" T_TEXT "\n", a); made = 0; return 0; }
        strcpy(a, d->id); if (!on && (w = warns(d)) && !sure) { Key k; printf(T_GW "%s." T_TEXT "\nSwitch it off anyway? (y/n) ", w); redraw(); k = getkey(-1); printf("\n"); if (k.ch != 'y' && k.ch != 'Y') { printf("It stays on.\n"); return 0; } sure = 1; if (!(d = dev_of(a))) return 1; }
        { char n[48]; strcpy(n, d->name); i = set(d, on, sure, say); made = 0; if (!i) { printf(T_BAD "%s: %s" T_TEXT "\n", n, say); return 1; } printf(T_HI "%s" T_TEXT " is switched %s, also after a restart.%s%s\n", n, on ? "on" : "off", say[0] ? " " : "", say); } return 0;
    }
    audio_look(); survey(1); for (i = 0; i < ndev; i++) { d = &dev[i]; if (d->kind != was) printf(T_SUB "%s" T_TEXT "\n", kinds[was = d->kind]); printf(T_HI "%3d" T_TEXT "  %-34s %s  %s\n", i + 1, d->name, d->sw == 1 ? T_OK "ON " T_TEXT : d->sw ? T_SUB "OFF" T_TEXT : "   ", d->state); }
    printf(plain() ? "In this start everything is on, whatever was switched off.\n" : T_SUB "devices off <number>" T_TEXT ", " T_SUB "devices on <number>" T_TEXT ", " T_SUB "devices use <number>" T_TEXT " for the sound. The window: " T_SUB "devices window" T_TEXT "\n"); return 0;
}
void devices_init(void) { add_command("devices", "everything in and on this PC, and a switch for it: devices [on <number> | off <number> | use <number> | window]", c_devices); }
