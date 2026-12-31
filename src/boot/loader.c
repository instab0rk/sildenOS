/* sildenOS boot manager (EFI/BOOT/BOOTX64.EFI). Kept small on purpose: it is the safety net.
 * Shows the snapshots, starts one, and falls back when a new snapshot does not come up. */
#include "../kernel/kernel.h"
EFI_HANDLE IH; EFI_ST *ST; EFI_BS *BS; Sys sys; static u64 t0, per = 1;
u64 rdtsc_(void); asm(".text\n.globl rdtsc_\nrdtsc_:\n rdtsc\n shl $32,%rdx\n or %rdx,%rax\n ret\n");
void *proto(EFI_HANDLE h, EFI_GUID g) { void *p = 0; if (!h || EFI_ERR(BS->HandleProtocol(h, &g, &p))) return 0; return p; }
void *locate(EFI_GUID g) { void *p = 0; if (EFI_ERR(BS->LocateProtocol(&g, 0, &p))) return 0; return p; }
void *page_alloc(size_t n) { u64 a = 0; return EFI_ERR(BS->AllocatePages(0, 2, (n + 4095) / 4096, &a)) ? 0 : (void *)a; }
void page_free(void *p, size_t n) { BS->FreePages((u64)p, (n + 4095) / 4096); }
u64 ticks_ms(void) { return (rdtsc_() - t0) / per; }
void cpu_idle(u64 t) {}
void check_break(void) {} void gpu_alive(void) {} void redraw(void) {} void net_tick(void) {} void acpi_tick(void) {}

static Snap *s; static int n, sel; static char msg[160];
static int idx(const char *name) { int i; for (i = 0; i < n; i++) if (!strcmp(s[i].name, name)) return i; return -1; }
static void draw(int left) {
    Rect r; int i, y, w = 84, h;
    if (w > sys.cols - 2) w = sys.cols - 2;
    h = n + 11; r = rect((sys.cols - w) / 2, (sys.rows - h) / 2, w, h); if (r.y < 0) r.y = 0;
    fill(rect(0, 0, sys.cols, sys.rows), ' ', C_TEXT, C_BACK); box(r, C_LINE, C_BACK, "sildenOS // boot");
    y = r.y + 2; text(r.x + 3, y++, C_SUB, C_BACK, "  %-10s %-17s %-6s %s", "SNAPSHOT", "CREATED", "STATE", "NOTE"); y++;
    for (i = 0; i < n; i++) { int bad = !strcmp(s[i].state, "bad"); fill(rect(r.x + 2, y, w - 4, 1), ' ', C_TEXT, i == sel ? C_INPUT : C_BACK); text(r.x + 3, y++, bad ? C_BAD : i == sel ? C_HI : C_TEXT, i == sel ? C_INPUT : C_BACK, "%s %-10s %-17s %-6s %.*s", i == sel ? ">" : " ", s[i].name, s[i].date, s[i].state, w > 50 ? w - 48 : 1, s[i].note); }
    y++; if (msg[0]) text(r.x + 3, y, C_GW, C_BACK, "%.*s", w - 6, msg);
    y += 2; if (left >= 0) text(r.x + 3, y, C_TEXT, C_BACK, "Starting " T_HI "%s" T_TEXT " in %d ...  press an arrow key to choose", n ? s[sel].name : "-", left); else text(r.x + 3, y, C_TEXT, C_BACK, T_HI "Enter" T_TEXT " start   " T_HI "S" T_TEXT " start in safe mode   " T_HI "F" T_TEXT " firmware/restart");
    flush();
}
static void menu_on(void) { if (!screen_hold) return; screen_hold = 0; invalidate(); }                     /* from the splash screen to the list */
int name_folder(int old);
/* does this kernel know the folder by its name of today? It was /silden before 1.68 */
static int knows(const char *k, size_t n) { size_t i; for (i = 0; i + 12 < n; i++) if (k[i] == '/' && !memcmp(k + i, "/system/snap", 12)) return 1; return 0; }
int monitor_word(void); void monitor_load(void);
/* load, check and start a snapshot; only returns when that failed */
static void start(int i, int safe) {
    if (!safe && !screen_hold) { screen_hold = 1; splash_draw(); } if (!safe) { splash_step(15, ""); splash_hint("                                                         "); } else menu_on();
    static char opt[100]; char p[200]; size_t len; char *k; EFI_HANDLE img; EFI_LOADED *li, *me = proto(IH, (EFI_GUID)G_LOADED); EFI_STATUS st; int trial = strcmp(s[i].state, "good") != 0;
    snprintf(p, sizeof p, "/system/snap/%s/kernel.efi", s[i].name);
    k = read_file(p, &len);
    if (!k || len != s[i].size || crc32(0, k, len) != s[i].crc) { snprintf(msg, sizeof msg, "%s: the kernel file is missing or damaged", s[i].name); s[i].tries = 99; strcpy(s[i].state, "bad"); if (!sys.readonly) snap_write(&s[i]); free(k); return; }
    if (trial && !sys.readonly) { s[i].tries++; snap_write(&s[i]); }
    if (!sys.readonly) name_folder(!knows(k, len));
    st = BS->LoadImage(0, IH, 0, k, len, &img);
    if (EFI_ERR(st)) { snprintf(msg, sizeof msg, "%s: the firmware refused it (%llx). Is Secure Boot off?", s[i].name, st); return; }
    li = proto(img, (EFI_GUID)G_LOADED); li->Device = me->Device;
    li->OptSize = snprintf(opt, sizeof opt, "slot=%s\nsafe=%d\nsplash=%d\nmonitor=%d\n", s[i].name, safe, screen_hold, monitor_word()) + 1; li->Opt = opt;
    BS->SetWatchdogTimer(90, 0x10000, 0, 0);                     /* a kernel that hangs while starting gets reset */
    st = BS->StartImage(img, 0, 0); BS->SetWatchdogTimer(0, 0, 0, 0);
    snprintf(msg, sizeof msg, "%s stopped by itself (%llx)", s[i].name, st);
}
u64 efi_main(EFI_HANDLE h, EFI_ST *st) {
    char def[32]; int i, menu = 0, hops; EFI_LOADED *li; u64 end;
    IH = h; ST = st; BS = st->BS; t0 = rdtsc_(); BS->Stall(20000); per = (rdtsc_() - t0) / 20; if (!per) per = 1;
    BS->SetWatchdogTimer(0, 0, 0, 0);
    li = proto(IH, (EFI_GUID)G_LOADED); input_init();
    ST->ConOut->OutputString(ST->ConOut, L"\r\nsildenOS boot manager: version 2.11, starting graphics ...\r\n");
    screen_hold = 1;                                              /* nothing is drawn before the splash screen */
    if (!screen_init()) { ST->ConOut->OutputString(ST->ConOut, L"sildenOS: this machine has no UEFI graphics output.\r\n"); BS->Stall(10000000); return 1; }
    if (!fs_init(li->Device)) { menu_on(); text(2, 2, C_BAD, C_BACK, "sildenOS: cannot read the disk it was started from."); flush(); BS->Stall(10000000); return 1; }
    load_themes(); monitor_load(); settings_load();
    { char *t = read_file("/system/video.cfg", 0); if (t && strstr(t, "fast")) video_wc(); free(t); }      /* the kernel found out that this works here; without it a full screen takes most of a second */
    splash_draw(); splash_step(0, ""); splash_hint("press any key for the list of snapshots, and safe mode");
    n = snap_list(&s);
    if (!n) { menu_on(); text(2, 2, C_BAD, C_BACK, "sildenOS: no snapshots found on this disk. Start from the USB stick and install again."); flush(); BS->Stall(20000000); return 1; }
    if (!snap_default(def) || (sel = idx(def)) < 0) { for (sel = n - 1; sel > 0 && strcmp(s[sel].state, "good"); sel--); snprintf(msg, sizeof msg, "boot.cfg was unreadable; chose %s", s[sel].name); }
    /* a new snapshot gets two attempts to come up; then go back to the one it was made from */
    for (hops = 0; hops < 20; hops++) {
        if (!strcmp(s[sel].state, "good") || (strcmp(s[sel].state, "bad") && s[sel].tries < 2)) break;
        strcpy(s[sel].state, "bad"); if (!sys.readonly) snap_write(&s[sel]);
        i = idx(s[sel].parent); if (i < 0 || i == sel) i = 0;
        snprintf(msg, sizeof msg, "%s did not start properly: rolled back to %s", s[sel].name, s[i].name); sel = i; if (!sys.readonly) set_default(s[sel].name);
    }
    { char *r = read_file("/system/session.cfg", 0); if (r && !strncmp(r, "resume=1", 8) && !msg[0]) { free(r); start(sel, 0); } else free(r); }   /* waking from sleep: no waiting */
    if (!msg[0]) for (end = ticks_ms() + 500;;) {               /* a moment to press a key */
        Key k; i64 left = (i64)(end - ticks_ms()); if (left <= 0) { start(sel, 0); menu = 1; break; }
        k = getkey(left > 100 ? 100 : (int)left); if (k.ch == 's' || k.ch == 'S') { start(sel, 1); menu = 1; break; } if (k.ch || k.key) { menu = 1; break; }
    }
    menu_on();
    for (;;) {
        end = ticks_ms() + 6000;
        while (!menu) { Key k; i64 left = (i64)(end - ticks_ms()); if (left <= 0) break; draw((int)(left + 999) / 1000); k = getkey(left > 250 ? 250 : (int)left); if (k.ch == '\n') break; if (k.ch || k.key) menu = 1; if (k.key == K_UP && sel) sel--; if (k.key == K_DOWN && sel < n - 1) sel++; }
        while (menu) { Key k; draw(-1); k = getkey(-1); if (k.key == K_UP && sel) sel--; else if (k.key == K_DOWN && sel < n - 1) sel++; else if (k.ch == '\n') break; else if (k.ch == 's' || k.ch == 'S') { start(sel, 1); } else if (k.ch == 'f' || k.ch == 'F') ST->RT->ResetSystem(0, 0, 0, 0); }
        msg[0] = 0; start(sel, 0); menu = 1; menu_on();
    }
}
