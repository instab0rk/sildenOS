/* The installer's menu. A start from the USB stick or disc shows this and nothing else: the system itself runs only from the disk it was installed on.
 * What the entries do is in install.c. */
#include "kernel.h"
extern int screen_hold, brk_flag, *nobreak; void side_lock(void), hotspot_clear(void), scroll_off(void), term_clear(void); int disks_count(void), disk_line(int i, char *o, int n, char *more, int m), disk_install(int i), installed_line(char *o, int n), cmd_repair(int, char **), c_hardware(int, char **);
typedef struct { char name[80], more[120]; int off, key; } Line; static Line L[40]; static int nl;
static void add(const char *name, const char *more, int off, int key) { Line *l = &L[nl]; if (nl == 40) return; nl++; snprintf(l->name, sizeof l->name, "%s", name); snprintf(l->more, sizeof l->more, "%s", more); l->off = off; l->key = key; }
static void mid(int y, int fg, const char *s) { int n = 0; const char *p = s; while (*p) if ((*p++ & 0xC0) != 0x80) n++; text((sys.cols - n) / 2, y, fg, C_BACK, "%s", s); }
static void draw(const char *head, const char *sub, int cur, int top, int most) {
    int w = 74, x, y, i; char t[160]; if (w > sys.cols - 4) w = sys.cols - 4; x = (sys.cols - w) / 2; y = (sys.rows - most * 3 - 8) / 2; if (y < 1) y = 1; fill(rect(0, 0, sys.cols, sys.rows), ' ', C_TEXT, C_BACK);
    snprintf(t, sizeof t, "%s %s", OS_NAME, OS_VERSION); mid(y, C_HI, t); mid(y + 1, C_SUB, strcmp(head, "menu") ? head : "Installer"); if (sub[0]) mid(y + 3, C_GW, sub); y += 5; box(rect(x - 2, y - 1, w + 4, most * 3 + 1), C_LINE, C_BACK, 0);
    for (i = 0; i < most && top + i < nl; i++) { Line *l = &L[top + i]; int on = top + i == cur, yy = y + i * 3; if (on) fill(rect(x - 1, yy, w + 2, 2), ' ', C_BACK, C_HI); if (l->key) text(x, yy, on ? C_BACK : C_PC, on ? C_HI : C_BACK, "%c", l->key - 32); text(x + 3, yy, on ? C_BACK : l->off ? C_SUB : C_TEXT, on ? C_HI : C_BACK, "%s", l->name); text(x + 3, yy + 1, on ? C_BACK : C_SUB, on ? C_HI : C_BACK, "%.*s", w - 4, l->more); }
    snprintf(t, sizeof t, "Up and down: choose    Enter: go on%s    Keyboard: %s", L[nl - 1].key ? "" : "    Esc: back", sys.keymap); mid(sys.rows - 2, C_SUB, t); flush();
}
/* which line, -1: Esc */
static int first;                                                               /* the key of the line that is chosen to begin with */
static int pick(const char *head, const char *sub) {
    int cur = 0, top = 0, most = (sys.rows - 11) / 3, i; if (most > nl) most = nl; if (most < 1) most = 1; while (cur < nl - 1 && L[cur].off) cur++; if (first) for (i = 0; i < nl; i++) if (L[i].key == first && !L[i].off) cur = i; first = 0; klog("SETUP %s\n", head);
    for (;;) { Key k; if (cur < top) top = cur; if (cur >= top + most) top = cur - most + 1; draw(head, sub, cur, top, most); k = getkey(1000); brk_flag = 0; if (k.key == K_ESC) return -1; if (k.key == K_DOWN || k.ch == 9) cur = (cur + 1) % nl; else if (k.key == K_UP) cur = (cur + nl - 1) % nl; else if (k.key == K_HOME) cur = 0; else if (k.key == K_END) cur = nl - 1; else if (k.ch == '\n') { if (!L[cur].off) return cur; } else if (k.ch && !k.ctrl && !k.alt) for (i = 0; i < nl; i++) if (L[i].key && (k.ch | 32) == L[i].key) { cur = i; if (!L[i].off) return i; } }
}
/* the words of a command need the terminal */
static void shown(void) { screen_hold = 0; term_clear(); invalidate(); redraw(); } /* what it says can be read before the menu comes back. Somebody may type the command for a restart here */
static void enter(void) { const char *a = read_line("\n" T_SUB "Enter: back to the menu " T_TEXT); if (!stricmp(a, "reboot") || !stricmp(a, "restart")) run_command("reboot"); if (!stricmp(a, "poweroff")) run_command("poweroff"); }
/* All went well: the menu says so, and RESTART is chosen. Otherwise what went wrong stays on the screen */
static const char *done_; static void after(int bad, const char *what) { if (bad) { enter(); return; } done_ = what; first = 's'; klog("SETUP done\n"); }
static void install_(void) {
    char a[90], b[130], t[200]; int n = disks_count(), i, *map = malloc((n + 1) * sizeof *map), k = 0; nl = 0; for (i = 0; i < n; i++) { int ok = disk_line(i, a, sizeof a, b, sizeof b); add(a, b, !ok, 0); map[k++] = i; }
    if (!n) add("No disk was found", "Is the storage set to AHCI or NVMe in the firmware's settings (not RAID)?", 1, 0); i = pick("Which disk?", "Everything on the disk you choose is erased: Windows, Linux and all files"); if (i < 0 || i >= n) { free(map); return; } i = map[i]; free(map); disk_line(i, a, sizeof a, b, sizeof b);
    shown(); printf("\n" T_HI "%s" T_TEXT "\n  %s\n\n" T_BAD "This disk is erased completely." T_TEXT " To do that, type " T_HI "ERASE" T_TEXT ". Only Enter goes back, and nothing is changed.\n", a, b); snprintf(t, sizeof t, "%s", read_line(T_HI "> ")); if (strcmp(t, "ERASE") && strcmp(t, "erase")) return; after(disk_install(i), "Installed. Take the USB stick out, then choose Restart");
}
int c_setup(int c, char **v) {
    char t[160], one[] = "", *none[] = { one, 0 }; if (!sys.installer) { printf("This is the menu of the USB stick. Here, " T_HI "update" T_TEXT " gets new versions.\n"); return 1; }
    for (;;) {
        int have = installed_line(t, sizeof t), r; nl = 0;
        add("Install", "Puts sildenOS on a disk of this PC. That disk is erased", 0, 'i'); add("Upgrade", have ? t : "No installed sildenOS was found", !have, 'u'); add("Repair the start", "Boot manager, firmware's list, which snapshot starts. Files stay", !have, 'r'); add("Forgotten password", have == 2 ? "Removes it. Files stay; the next start asks for a new one" : "No installed sildenOS with a password was found", have != 2, 'f');
        add("Hardware", "What is in this PC", 0, 'h'); add("Keyboard", !sys.keymap[0] || sys.keymap[0] == 'u' ? "US now; Enter changes to Norwegian" : sys.keymap[2] ? "Norwegian for Apple's keyboards now; Enter changes to US" : "Norwegian now; Enter changes to the one for Apple's keyboards", 0, 'k'); add("Restart", "Take the USB stick out first to start from the disk", 0, 's'); add("Switch off", "Nothing is changed", 0, 'o'); add("Command line", "For experts: disks, install, upgrade, repair. setup comes back here", 0, 'c');
        r = pick("menu", done_ ? done_ : ""); done_ = 0; if (r < 0) continue; if (r == 0) { install_(); continue; } if (r == 5) { run_command(sys.keymap[0] != 'n' ? "keymap no" : sys.keymap[2] ? "keymap us" : "keymap no-mac"); continue; } if (r == 6) { shown(); run_command("reboot"); continue; } if (r == 7) { shown(); run_command("poweroff"); continue; }
        shown(); if (r == 8) return 0; if (r == 1) { after(cmd_upgrade(1, none), "Upgraded. Take the USB stick out, then choose Restart"); continue; } if (r == 2) cmd_repair(1, none); if (r == 3) { after(cmd_forgot(1, none), "The password is removed. Take the USB stick out, then choose Restart"); continue; } if (r == 4) c_hardware(1, none); enter();
    }
}
