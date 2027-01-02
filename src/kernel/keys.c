/* The keys that work everywhere, and other ones for them. Everything in the kernel knows only the usual keys. A key that is chosen in the file
 * /home/config/sildenOS.conf is turned into the usual one before anything else sees it; the usual key of something that has another one then does nothing.
 * A key can also stand for a command. The file is read by /src/live/config.wren. */
#include "kernel.h"
static const struct { const char *name, *keys, *what; int scope; } acts[] = {
    { "search", "Start+Space", "the search window" }, { "shortcuts", "Start+H", "all the keys" }, { "terminal", "Start+Enter", "one more terminal" }, { "close", "Start+Q", "closes the window" },
    { "desktop", "Start+D", "back to the terminals" }, { "browser", "Start+B", "Firefox or sildenWEB" }, { "files", "Start+E", "your files and folders" }, { "quick", "Start+A", "quick settings" }, { "calendar", "Start+C", "the calendar" },
    { "bluetooth", "Start+K", "the Bluetooth window" }, { "windows", "Alt+Tab", "all windows on all screens; Tab goes on, letting go of Alt goes there" }, { "sildscope", "Ctrl+Shift+Esc, Ctrl+Alt+Delete", "SILDSCOPE in the middle of the screen, and away again" }, { "power", "Start+P", "lock, sleep, restart, power off" }, { "lock", "Start+L", "locks the PC" },
    { "next workspace", "Start+Ctrl+Alt+Right, Ctrl+PgDn", "the next workspace" }, { "previous workspace", "Start+Ctrl+Alt+Left, Ctrl+PgUp", "the workspace before" },
    { "left window", "Start+Left", "the window to the left gets the keys" }, { "right window", "Start+Right", "the window to the right" }, { "upper window", "Start+Up", "the window above" }, { "lower window", "Start+Down", "the window below" },
    { "float", "Start+V", "lets the window float above the others, or puts it back among them" }, { "move left", "Start+Shift+Left", "takes the window to the left" }, { "move right", "Start+Shift+Right", "takes it to the right" }, { "move up", "Start+Shift+Up", "takes it up" }, { "move down", "Start+Shift+Down", "takes it down" }, { "whole screen", "Start+F", "this window alone, and back" },
    { "screens", "Start+Shift+M", "the window for the screens" }, { "monitor", "Start+M", "what the monitor shows: the next choice" }, { "other screen", "Start+Tab", "the keys go to the other screen" },
    { "swap screens", "Start+O", "changes what is on the two screens over" }, { "turn", "Start+T", "the laptop's screen, or this monitor, upside down, and back" },
    { "screenshot", "Start+S, Print", "a picture of the screen" }, { "screenshot part", "Start+Shift+S, Shift+Print", "a picture of a part of it" }, { "draw", "Start+Shift+D", "draws on the screen" },
    { "wallpaper", "Start+Shift+W", "the next wallpaper" }, { "theme", "F12", "the next theme" }, { "bigger", "Ctrl+Plus", "bigger text" }, { "smaller", "Ctrl+Minus", "smaller text" }, { "normal size", "Ctrl+0", "text that fits the screen" },
    { "louder", "VolumeUp", "louder" }, { "quieter", "VolumeDown", "quieter" }, { "mute", "Mute", "sound off and on" },
    { "save", "Ctrl+S", "saves and applies", 1 }, { "run", "Ctrl+R", "runs the program", 1 }, { "find", "Ctrl+F", "finds while you type", 1 }, { "replace", "Ctrl+H", "finds and replaces", 1 }, { "undo", "Ctrl+Z", "takes back the last change", 1 }, { "redo", "Ctrl+Y, Ctrl+Shift+Z", "does it again", 1 },
    { "all", "Ctrl+A", "marks everything", 1 }, { "copy", "Ctrl+C", "copies what is marked, or the line", 1 }, { "cut", "Ctrl+X, Ctrl+K", "the same, and takes it away", 1 }, { "twice", "Ctrl+D", "writes the line or what is marked twice", 1 }, { "line up", "Alt+Up", "moves the line up", 1 }, { "line down", "Alt+Down", "moves it down", 1 },
    { "note", "Ctrl+/, Ctrl+7, Ctrl+'", "makes a comment of it, or the opposite", 1 }, { "go to line", "Ctrl+G", "asks for the number", 1 }, { "new file", "Ctrl+N", "asks for the name", 1 }, { "close", "Ctrl+W", "closes the file", 1 }, { "read again", "Ctrl+Q", "without your changes", 1 },
    { "next file", "Ctrl+Tab, Alt+Right", "the next open file", 1 }, { "file before", "Ctrl+Shift+Tab, Alt+Left", "the one before", 1 }, { "beside", "Ctrl+B", "one more file beside this one", 1 } };
#define ACTS ((int)(sizeof acts / sizeof *acts))
static const struct { const char *name; int key; } named[] = { { "Up", K_UP }, { "Down", K_DOWN }, { "Left", K_LEFT }, { "Right", K_RIGHT }, { "Home", K_HOME }, { "End", K_END }, { "Insert", K_INS }, { "Delete", K_DEL }, { "PgUp", K_PGUP }, { "PgDn", K_PGDN }, { "PageUp", K_PGUP }, { "PageDown", K_PGDN },
    { "Esc", K_ESC }, { "Print", K_PRINT }, { "VolumeUp", K_VOLUP }, { "VolumeDown", K_VOLDOWN }, { "Mute", K_MUTE }, { "Enter", -'\n' }, { "Space", -' ' }, { "Tab", -9 }, { "Backspace", -8 }, { "Plus", -'+' }, { "Minus", -'-' }, { "Comma", -',' }, { 0, 0 } };
typedef struct { Key k; int act, scope; char *run; } Bind;                /* act: -1 a command */
static Bind bind_[120]; static int nbind; static char other[ACTS]; /* other: this one has a key of its own choice */
static int fold(int c) { return c < 128 ? tolower(c) : (c >= 0xC0 && c <= 0xDE && c != 0xD7) ? c + 32 : c; }
/* "Start+Shift+M" */
static int parse(const char *s, Key *k) {
    char w[24]; int n, i; memset(k, 0, sizeof *k);
    for (;;) {
        while (*s == ' ') s++; for (n = 0; *s && (*s != '+' || !n) && n < 23; ) w[n++] = *s++; while (n && w[n - 1] == ' ') n--; w[n] = 0; if (!n) return 0;
        if (*s == '+') { s++; if (!stricmp(w, "Start") || !stricmp(w, "Win") || !stricmp(w, "Super")) k->logo = 1; else if (!stricmp(w, "Ctrl")) k->ctrl = 1; else if (!stricmp(w, "Alt")) k->alt = 1; else if (!stricmp(w, "Shift")) k->shift = 1; else return 0; continue; }
        if (*s) return 0; if ((w[0] == 'F' || w[0] == 'f') && isdigit((u8)w[1])) { i = atoi(w + 1); if (i < 1 || i > 12) return 0; k->key = K_F1 + i - 1; return 1; }
        for (i = 0; named[i].name; i++) if (!stricmp(w, named[i].name)) { if (named[i].key < 0) k->ch = -named[i].key; else k->key = named[i].key; return 1; }
        { const char *p = w; int utf8_next(const char **); i = utf8_next(&p); if (*p || i < 33) return 0; k->ch = fold(i); return 1; }
    }
}
/* a letter typed with Shift comes as a capital, and not every keyboard says that Shift is down */
static int same(Key a, Key b) {
    int up; if (a.logo != b.logo || a.ctrl != b.ctrl || a.alt != b.alt || a.key != b.key) return 0; if (a.key) return a.shift == b.shift; up = a.ch != fold(a.ch); if (fold(a.ch) != b.ch) return 0;
    return b.ch == fold(b.ch) && (tolower(b.ch) != toupper(b.ch) || b.ch >= 0xE0 || b.ch <= 32) ? (a.shift || up) == b.shift : b.shift ? a.shift : 1;      /* a sign such as ! needs Shift anyway */
}
/* each key of a list such as "Start+S, Print" */
static int each(const char *list, int i, char *o) { while (i--) { if (!(list = strchr(list, ','))) return 0; list++; } while (*list == ' ') list++; for (i = 0; *list && *list != ',' && i < 39; ) o[i++] = *list++; while (i && o[i - 1] == ' ') i--; o[i] = 0; return i > 0; }
void keys_clear(void) { while (nbind) free(bind_[--nbind].run); memset(other, 0, sizeof other); }
/* act: the name of something, with its keys, or "none"; or, when there is no such thing, 0 is given back. Otherwise what is wrong with it, or "" */
const char *keys_set(int scope, const char *act, const char *list) {
    static const char *const old[] = { "left terminal", "left window", "right terminal", "right window", "upper terminal", "upper window", "lower terminal", "lower window" };      /* what they were called before 1.74 */
    static char bad[100]; char one[40]; int a, i; Key k; for (i = 0; i < 8 && !scope; i += 2) if (!stricmp(act, old[i])) act = old[i + 1]; for (a = 0; a < ACTS && (acts[a].scope != scope || stricmp(acts[a].name, act)); a++); if (a == ACTS) return 0;
    if (!stricmp(list, "none")) { other[a] = 1; return ""; }
    for (i = 0; each(list, i, one); i++) { if (!parse(one, &k)) { snprintf(bad, sizeof bad, "%s is not a key", one); return bad; } if (nbind == 120) return "too many keys"; bind_[nbind].k = k; bind_[nbind].act = a; bind_[nbind].scope = scope; bind_[nbind++].run = 0; other[a] = 1; }
    return i ? "" : "a key is missing";
}
/* a command, or the name of something that gets one more key. 0: that is not a key */
int keys_run(int scope, const char *key, const char *what) { Key k; int a; if (!parse(key, &k) || nbind == 120) return 0; for (a = 0; a < ACTS && (acts[a].scope != scope || stricmp(acts[a].name, what)); a++); bind_[nbind].k = k; bind_[nbind].scope = scope; bind_[nbind].act = a < ACTS ? a : -1; bind_[nbind++].run = a < ACTS ? 0 : strdup(what); return 1; }
/* before anything else gets it. 1: it is done, or it has no meaning any more */
int keys_change(int scope, Key *k) {
    int i, j; char one[40]; Key u; if (!nbind) { for (i = 0; i < ACTS && !other[i]; i++); if (i == ACTS) return 0; }      /* nearly always */
    if (!k->ch && !k->key) return 0;
    for (i = nbind - 1; i >= 0; i--) if (bind_[i].scope == scope && same(*k, bind_[i].k)) {
        if (bind_[i].act < 0) { char c[300]; snprintf(c, sizeof c, "%s", bind_[i].run); klog("keys: %s\n", c); spot_command(c, 1); return 1; }
        each(acts[bind_[i].act].keys, 0, one); parse(one, &u); if (u.shift && !u.key && !u.ctrl) u.ch = toupper(u.ch); *k = u; return 0;
    }
    for (i = 0; i < ACTS; i++) if (other[i] && acts[i].scope == scope) for (j = 0; each(acts[i].keys, j, one); j++) if (parse(one, &u) && same(*k, u)) return 1;
    return 0;
}
/* for a list: the keys that it has now */
int keys_at(int scope, int i, const char **name, const char **what, const char **usual, char *now) {
    int j, n = 0; for (j = 0; j < ACTS; j++) if (acts[j].scope == scope && !i--) break; if (j == ACTS) return 0; i = j; *name = acts[i].name; *what = acts[i].what; *usual = acts[i].keys; now[0] = 0; if (!other[i]) n = sprintf(now, "%s", acts[i].keys);
    for (j = 0; j < nbind && n < 100; j++) if (bind_[j].act == i) { Key k = bind_[j].k; int m; n += sprintf(now + n, "%s%s%s%s%s", n ? ", " : "", k.logo ? "Start+" : "", k.ctrl ? "Ctrl+" : "", k.alt ? "Alt+" : "", k.shift ? "Shift+" : "");
        if (k.key >= K_F1 && k.key <= K_F12) n += sprintf(now + n, "F%d", k.key - K_F1 + 1); else { for (m = 0; named[m].name && named[m].key != (k.key ? k.key : -k.ch); m++); if (named[m].name) n += sprintf(now + n, "%s", named[m].name); else { int c = k.ch >= 0xE0 ? k.ch - 32 : toupper(k.ch); if (c >= 0x80) now[n++] = 0xC0 | c >> 6, c = 0x80 | (c & 63); now[n++] = c; now[n] = 0; } } }
    if (!n) strcpy(now, "none"); return 1;
}
