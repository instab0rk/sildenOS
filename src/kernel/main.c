/* Kernel entry point. */
#include "kernel.h"
void on_stack(void *top, void (*fn)(void));

/* a USB stick or a disc (also through Ventoy): such a start is for installing, so the laptop's own extras stay off */
static int removable(EFI_HANDLE dev) {
    EFI_DP *d = proto(dev, (EFI_GUID)G_DP);
    for (; d && d->Type != 0x7f; d = (EFI_DP *)((u8 *)d + d->Len)) {
        if (d->Len < 4) break;
        if (d->Type == 3 && (d->SubType == 5 || d->SubType == 15 || d->SubType == 16)) return 1;     /* USB */
        if (d->Type == 4 && d->SubType == 2) return 1;                                              /* CD/DVD */
    }
    return 0;
}
extern char user_name[];
static void loading(int i, int n, const char *name) { splash_step(45 + 45 * i / (n ? n : 1), name); }
static void kernel_main(void) {
    char p[300], o[200], v[40]; EFI_LOADED *li = proto(IH, (EFI_GUID)G_LOADED); int i;
    klog("\n" OS_NAME " " OS_VERSION " kernel\n");
    o[0] = 0; if (li->Opt && li->OptSize && li->OptSize < sizeof o) memcpy(o, li->Opt, li->OptSize), o[li->OptSize] = 0;
    if (!cfg_get(o, "slot", sys.snapshot, 32)) strcpy(sys.snapshot, "fresh");
    sys.safemode = cfg_get(o, "safe", v, 40) && atoi(v);
    cpu_init(); input_init();
    for (i = 0; i < 40 && ST->Vendor[i]; i++) sys.firmware[i] = (char)ST->Vendor[i]; sprintf(sys.firmware + i, "  UEFI %d.%d", ST->h.rev >> 16, (ST->h.rev & 0xffff) / 10);
    screen_hold = !sys.safemode; if (screen_hold && cfg_get(o, "splash", v, 40) && atoi(v)) screen_keep();       /* the boot manager's splash screen stays */
    if (cfg_get(o, "monitor", v, 40) && v[0] >= '0' && v[0] <= '9') { void monitor_from(int n); monitor_from(atoi(v)); }
    if (!screen_init()) { u16 *m = L"sildenOS: this machine has no UEFI graphics output.\r\n"; ST->ConOut->OutputString(ST->ConOut, m); BS->Stall(10000000); reboot(0); }
    term_init(); shell_init();
    { void disk_init(void); disk_init(); }
    if (!fs_init(li->Device)) { splash_end(); fill(rect(0, 0, sys.cols, sys.rows), ' ', C_TEXT, C_BACK); text(3, 3, C_BAD, C_BACK, "Cannot open the disk this system was started from."); flush(); BS->Stall(10000000); reboot(0); }
    /* the image built for USB sticks and discs carries /system/installer (the installer does not copy it), so any way
     * of starting it counts, Ventoy included */
    sys.installer = sys.readonly || removable(li->Device) || exists("/system/installer") == 1;
    { int stick = sys.installer;
      if (sys.installer && !sys.readonly) { char *t = read_file("/system/installer.cfg", 0); if (t && strstr(t, "off")) sys.installer = 0; free(t); }
      klog("started from %s\n", sys.installer ? "a USB stick or disc: installer mode" : stick ? "a USB stick, everything on (installer off)" : "an internal disk"); }
    if (sys.installer) sys.safemode = 1;                       /* installing needs the screen, the disks and keys: nothing more */
    { void nv_early(void); nv_early(); }
    { void home_init(void); home_init(); void ssd_start(void); ssd_start(); }
    if (!sys.installer) { void user_load(void); user_load(); }          /* safe mode asks for the password as well */
    if (!sys.safemode) {
        { void log_begin(void); log_begin(); } settings_load(); { void letters_load(const char *); char *t = read_file("/system/settings.cfg", 0), w[300] = ""; if (t) cfg_get(t, "letters", w, sizeof w); free(t); letters_load(w); } { void monitor_load(void); monitor_load(); void fold_load(void); fold_load(); } alias_load(); fw_load(); session_load();
        snprintf(p, sizeof p, "/system/snap/%s/src/config/themes.wren", sys.snapshot);
        { char *t = read_file(p, 0); if (t) { wren_load("/src/config/themes.wren", t); free(t); } }
    }
    if (!(cfg_get(o, "splash", v, 40) && atoi(v))) splash_draw(); else splash_go_on(15);
    int back = 0;                                            /* after sleep: Firefox comes back by itself, nobody waits for it */
    splash_step(35, "screen and keyboard"); video_init(); if (!sys.safemode) { int monitor_start(void); if (monitor_start()) splash_draw(), splash_go_on(35); } kbd_init(); { void usbhid_tick(void); usbhid_tick(); }
    if (session_resumed()) term_restore("/system/session.term");
    redraw();
    printf(T_HI "%s %s" T_TEXT "  snapshot " T_PC "%s" T_TEXT "\n", OS_NAME, OS_VERSION, sys.snapshot);
    if (sys.installer) printf(T_HI "sildenOS installer" T_TEXT ". " T_HI "disks" T_TEXT ", " T_HI "install" T_TEXT ", " T_HI "upgrade" T_TEXT ", " T_HI "repair" T_TEXT ", " T_HI "forgot" T_TEXT "; " T_HI "setup" T_TEXT " is the menu.\n");
    else if (sys.safemode) { printf(T_GW "Safe mode: live files and settings were not loaded." T_TEXT "\n"); if (exists("/system/home.cfg") == 1) printf("Your files are on STDfs: " T_HI "stdfs on" T_TEXT " opens /home.\n"); }
    else { void linux_init(void); update_boot(); linux_init(); snprintf(p, sizeof p, "/system/snap/%s/src/live", sys.snapshot); if (exists(p) != 2) strcpy(p, "/src/live");      /* STDfs could not be opened: the copy on FAT */ { void builtin_init(void); builtin_init(); } load_step = loading; cc_load_all(p, 0); load_step = 0; { void programs_boot(void); programs_boot(); } }
    back = session_resumed(); if (back) { ed_session(0); printf(T_OK "Welcome back." T_TEXT " Everything is as you left it.\n"); session_done(); }
    BS->SetWatchdogTimer(0, 0, 0, 0);                        /* we got this far; the boot manager armed it */
    if (!sys.safemode) { void linux_boot(void), boot_wait(void), swap_begin(void); swap_begin(); { void micstub_init(void); micstub_init(); } bt_boot(); linux_boot(); if (!back) boot_wait(); }
    { int nv_auto(void); if (nv_auto()) splash_draw(); }
    { void user_boot(void); user_boot(); }
    if (!back && !sys.installer && !sys.safemode && !strcmp(sys.cwd, "/src") && exists("/home") == 2) strcpy(sys.cwd, "/home");      /* the terminal begins where your files are, not in the system's own source */
    splash_step(100, "ready");
    if (!sys.installer && src_diff(0)) printf(T_GW "/src has changes that are not in a snapshot." T_TEXT " " T_HI "diff" T_TEXT " shows them, " T_HI "build" T_TEXT " keeps them.\n");
    if (!sys.installer) printf("Type " T_HI "help" T_TEXT " for commands, " T_HI "Start+Space" T_TEXT " to find programs, files and settings, " T_HI "Start+H" T_TEXT " for all the keys.\n" T_HI "Start+Enter" T_TEXT " opens one more terminal, " T_HI "Start+Q" T_TEXT " closes a window, " T_HI "Start+B" T_TEXT " is the browser.\n");
    if (!back) { void hello_new(void); hello_new(); }
    { int log_crashed(void); if (log_crashed()) printf(T_GW "sildenOS did not end properly last time: a crash, or the power was cut." T_TEXT " " T_HI "log crash" T_TEXT " shows what happened just before.\n"); }
    set_status(C_TEXT, "Ready"); { void linux_hint(void); linux_hint(); } splash_end(); redraw();
    if (!back && !sys.safemode && !sys.installer) { void audio_jingle(int start); audio_jingle(1); }
    { void lag_start(void); lag_start(); }
    klog("READY %s %dx%d ro=%d live=%d\n", sys.snapshot, sys.xres, sys.yres, sys.readonly, sys.nmodules);
    if (sys.installer) { int c_setup(int c, char **v); c_setup(0, 0); }
    for (;;) {
        char *l, *c;
        l = strdup(read_line(0)); for (c = l; *c == ' '; c++); if (*c) { void run_typed(const char *), claude_typed(void); claude_typed(); run_typed(c); } free(l);
    }
}
u64 efi_main(EFI_HANDLE h, EFI_ST *st) {
    IH = h; ST = st; BS = st->BS;
    on_stack((u8 *)page_alloc(8 << 20) + (8 << 20) - 64, kernel_main);      /* the firmware stack is too small for a compiler */
    return 0;
}
