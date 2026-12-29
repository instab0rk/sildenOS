/* "update": a newer sildenOS from the internet, without a USB stick.
 *
 * Every release on GitHub has, beside the ISO, a small text (update.txt) that says which version it is, what is new, and which files belong
 * to it with their sizes and SHA-256 sums; one file with sildenOS itself (the "pack": kernel, boot manager, source, fonts, firmware, programs);
 * and the Linux behind the WEB tab in parts, which are only fetched when it is another one than on this disk. tools/release.py makes them.
 *
 * Everything is fetched and checked first. Only then something changes: the new version becomes the next snapshot, as "upgrade" from a stick
 * does it, so that the boot manager goes back to the old one by itself if the new one does not start. */
#include "kernel.h"
#include "net.h"
#include "http.h"
#include "../vendor/bearssl/inner.h"
#define FROM "https://github.com/instab0rk/sildenOS/releases"
#define IMG "/system/linux/system.img"
#define ID "/system/linux/id"
static const char CFG[] = "/system/update.cfg";
extern int *nobreak; long long js_wall_ms(void); int net_online(void); int web_running(void); void web_goodbye(void); void web_halt(void); int ed_modified(void); extern int locked, screen_hold;
int clock_known(void); int inflate_any(const u8 *in, size_t n, u8 **out, size_t *outn, size_t limit, char *why, int wn); EFI_FILE *file_open(const char *path, int write);
typedef struct { char name[100], sum[65]; int size; } Part;
static struct { char version[24], date[24], linux_[65], notes[12][260]; int nnotes, nparts; Part pack, part[16]; } R;
static char from[300]; static int daily = 1; static u64 last; static char told[24];

static void cfg(void) { char *t = read_file(CFG, 0), v[24]; strcpy(from, FROM); if (!t) return; cfg_get(t, "from", from, sizeof from); if (!from[0]) strcpy(from, FROM); if (cfg_get(t, "notify", v, 24)) daily = strcmp(v, "off") != 0; if (cfg_get(t, "last", v, 24)) last = strtoull(v, 0, 10); cfg_get(t, "told", told, sizeof told); free(t); }
static void cfg_save(void) { char b[500], f[320] = ""; if (strcmp(from, FROM)) snprintf(f, sizeof f, "from=%s\n", from); snprintf(b, sizeof b, "%snotify=%s\nlast=%llu\ntold=%s\n", f, daily ? "on" : "off", (unsigned long long)last, told); if (!sys.readonly) write_file(CFG, b, strlen(b)); }
/* 1.9 is older than 1.10. > 0: a is newer */
static int newer(const char *a, const char *b) { for (;;) { int x = (int)strtoul(a, (char **)&a, 10), y = (int)strtoul(b, (char **)&b, 10); if (x != y) return x - y; if (*a != '.' && *b != '.') return 0; if (*a == '.') a++; if (*b == '.') b++; } }
static void hex(const u8 *h, char *o) { int i; for (i = 0; i < 32; i++) sprintf(o + i * 2, "%02x", h[i]); }
static int right(const void *d, size_t n, const Part *p) { br_sha256_context c; u8 h[32]; char s[65]; if (n != (size_t)p->size) return 0; br_sha256_init(&c); br_sha256_update(&c, d, n); br_sha256_out(&c, h); hex(h, s); return !strcmp(s, p->sum); }
static int file_sum(const char *path, char *o) {                                  /* of a large file, in pieces */
    EFI_FILE *f = file_open(path, 0); br_sha256_context c; u8 h[32], *b; u64 n; int ok = 1; o[0] = 0; if (!f) return 0; if (!(b = malloc(1 << 20))) { f->Close(f); return 0; } br_sha256_init(&c);
    for (;;) { n = 1 << 20; if (EFI_ERR(f->Read(f, &n, b))) { ok = 0; break; } if (!n) break; br_sha256_update(&c, b, n); getkey(0); } free(b); f->Close(f); if (ok) br_sha256_out(&c, h), hex(h, o); return ok;
}
static int plain(const char *s) { if (!*s || *s == '.') return 0; for (; *s; s++) if (!isalnum((u8)*s) && !strchr("._-", *s)) return 0; return 1; }      /* a name of a file, and nothing that leads elsewhere */
static int part(const char *s, Part *p) { char n[24]; int i = 0, k; memset(p, 0, sizeof *p); while (*s && *s != ' ' && i < 99) p->name[i++] = *s++; while (*s == ' ') s++; for (k = 0; isdigit((u8)*s) && k < 10; ) n[k++] = *s++; n[k] = 0; p->size = atoi(n); while (*s == ' ') s++; for (k = 0; isxdigit((u8)*s) && k < 64; ) p->sum[k++] = (char)tolower((u8)*s++); return plain(p->name) && k == 64 && p->size > 0 && p->size <= 60 << 20; }
/* update.txt into R */
static int understand(const char *t) {
    char l[400]; int n, ok = 1; memset(&R, 0, sizeof R);
    while (*t) { for (n = 0; *t && *t != '\n'; t++) if (*t != '\r' && n < 399) l[n++] = *t; l[n] = 0; if (*t) t++;
        if (!strncmp(l, "version=", 8)) snprintf(R.version, 24, "%s", l + 8); else if (!strncmp(l, "date=", 5)) snprintf(R.date, 24, "%s", l + 5); else if (!strncmp(l, "linux=", 6)) snprintf(R.linux_, 65, "%s", l + 6);
        else if (!strncmp(l, "note=", 5)) { if (R.nnotes < 12) snprintf(R.notes[R.nnotes++], 260, "%s", l + 5); } else if (!strncmp(l, "pack=", 5)) ok = ok && part(l + 5, &R.pack);
        else if (!strncmp(l, "part=", 5)) { if (R.nparts < 16) ok = part(l + 5, &R.part[R.nparts++]) && ok; else ok = 0; } }
    return ok && isdigit((u8)R.version[0]) && plain(R.version) && R.pack.name[0];
}
/* gets a file. bar: what to say meanwhile; Esc stops. 0 with the reason in why */
static int fetch(const char *url, Http *r, const char *bar, int done, int all, char *why) {
    HReq *q; u64 shown = 0; int ok; memset(r, 0, sizeof *r); if (!net_online()) { strcpy(why, "no internet connection (see: net, wifi)"); return 0; }
    q = http_start(url, 0, 0, "*/*", H_NOCOOKIE | H_QUIET);
    while (q->state != 2) { Key k = getkey(5); if (k.key == K_ESC || (k.ctrl && k.ch == 'c')) { http_drop(q); strcpy(why, "stopped"); return 0; }
        if (bar && ticks_ms() - shown > 250) { shown = ticks_ms(); if (all) set_status(C_TEXT, "%s: %d%%, %d of %d MB   (Esc stops)", bar, (int)((i64)(done + q->got) * 100 / all), (done + q->got) >> 20, (all + (1 << 19)) >> 20); else set_status(C_TEXT, "%s ...", bar); redraw(); } }
    ok = q->ok && q->r.status == 200 && !q->r.error[0]; if (ok) { *r = q->r; q->r.data = 0; q->r.len = 0; } else if (q->r.error[0]) snprintf(why, 160, "%s", q->r.error); else snprintf(why, 160, q->r.status == 404 ? "there is no release yet" : "the server answered with status %d", q->r.status); http_drop(q); return ok;
}
static int ask(char *why, const char *bar) { char u[400]; Http r; int ok; cfg(); snprintf(u, sizeof u, "%s/latest/download/update.txt", from); if (!fetch(u, &r, bar, 0, 0, why)) return 0; ok = understand(r.data); http_free(&r); if (!ok) strcpy(why, "the release has a list that this version does not understand; upgrade with the ISO"); last = (u64)js_wall_ms() / 1000; cfg_save(); return ok; }

/* ---- the pack: "SILDENPACK1\n", then for every file the length of its name, its size, name, contents ---- */
typedef struct { u8 *d; size_t n, at; } Pack; typedef struct { char name[300]; u8 *d; u32 n; } Item;
static int next(Pack *p, Item *i) { u32 l; if (p->at + 8 > p->n) return -1; l = *(u32 *)(p->d + p->at); i->n = *(u32 *)(p->d + p->at + 4); p->at += 8; if (!l) return 0; if (l > 299 || p->at + l + (size_t)i->n > p->n) return -1; memcpy(i->name, p->d + p->at, l); i->name[l] = 0; p->at += l; i->d = p->d + p->at; p->at += i->n; if (i->name[0] == '/' || strstr(i->name, "..") || strchr(i->name, '\\')) return -1; return 1; }
static Item *find(Pack *p, const char *name) { static Item i; p->at = 12; while (next(p, &i) == 1) if (!strcmp(i.name, name)) return &i; return 0; }
static int whole(Pack *p) { Item i; int r, n = 0; if (p->n < 20 || memcmp(p->d, "SILDENPACK1\n", 12)) return 0; p->at = 12; while ((r = next(p, &i)) == 1) n++; return !r && n > 100 && find(p, "kernel.efi") && find(p, "src/build.lst") && find(p, "efi/boot/bootx64.efi"); }
/* everything below a folder of the pack to a folder of the disk */
static int unpack(Pack *p, const char *pre, const char *to) {
    Item i; char o[600], dir[600] = "", *s; int l = (int)strlen(pre), n = 0; p->at = 12;
    while (next(p, &i) == 1) { if (strncmp(i.name, pre, l)) continue; snprintf(o, sizeof o, "%s%s", to, i.name + l); s = strrchr(o, '/'); *s = 0; if (strcmp(o, dir)) { if (!make_dir(o)) return 0; strcpy(dir, o); } *s = '/'; if (!write_file_raw(o, i.d, i.n)) return 0; if (!(++n & 7)) { set_status(C_TEXT, "Writing %s ...", o); redraw(); } }
    return 1;
}
/* the programs that came along with sildenOS: own changes to them are kept aside, what they have saved (Data) stays */
static void keep_programs(void) { Entry *e; int n = list_dir("/home/programs", &e), z, y; char p[300], q[300]; static const char *const part[] = { "main.wren", "Modules" }; if (exists("/home/programs/built-in") == 2) { make_dir("/home/before-upgrade/programs"); copy_path("/home/programs/built-in", "/home/before-upgrade/programs/built-in"); } if (n < 0) return; for (z = 0; z < n; z++) if (e[z].dir) for (y = 0; y < 2; y++) { snprintf(p, 300, "/home/programs/%s/%s", e[z].name, part[y]); if (!exists(p)) continue; snprintf(q, 300, "/home/before-upgrade/programs/%s", e[z].name); make_dir(q); snprintf(q, 300, "/home/before-upgrade/programs/%s/%s", e[z].name, part[y]); copy_path(p, q); } free(e); }
static void boot_manager(Pack *p) {                                             /* the old one is kept beside it, and comes back if the new one cannot be read back */
    size_t on, m; char *o = read_file("/efi/boot/bootx64.efi", &on), *q; Item *i = find(p, "efi/boot/bootx64.efi"); if (o && i && (i->n != on || memcmp(i->d, o, on)) && write_file("/efi/boot/bootx64.old", o, on)) { int good = write_file("/efi/boot/bootx64.efi", i->d, i->n); q = read_file("/efi/boot/bootx64.efi", &m); if (!good || !q || m != i->n || memcmp(q, i->d, m)) write_file("/efi/boot/bootx64.efi", o, on); free(q); } free(o);
}
/* Linux: the new image gets its name only when it is complete and right. "ok" is in between, for a power cut at the wrong moment (update_boot) */
static int linux_get(int done, int all, char *why) {
    Http r; char u[400], s[65]; int i, ok = 1; EFI_FILE *f; remove_path("/system/linux/system.new"); make_dir("/system/linux"); if (!(f = file_open("/system/linux/system.new", 1))) { strcpy(why, "the disk cannot be written"); return 0; }
    for (i = 0; i < R.nparts && ok; i++) { snprintf(u, sizeof u, "%s/download/v%s/%s", from, R.version, R.part[i].name); if (!fetch(u, &r, "Fetching Linux for Firefox", done, all, why)) { ok = 0; break; } done += R.part[i].size;
        if (!right(r.data, r.len, &R.part[i])) { snprintf(why, 160, "%s arrived damaged", R.part[i].name); ok = 0; } else { size_t at = 0; while (at < r.len && ok) { u64 k = r.len - at > 1 << 20 ? 1 << 20 : r.len - at, w = k; if (EFI_ERR(f->Write(f, &w, r.data + at)) || w != k) ok = 0, strcpy(why, "the disk is full"); at += k; } } http_free(&r); }
    if (EFI_ERR(f->Flush(f)) && ok) ok = 0, strcpy(why, "the disk is full"); if (EFI_ERR(f->Close(f)) && ok) ok = 0, strcpy(why, "the disk is full");
    if (ok) { set_status(C_TEXT, "Checking Linux ..."); redraw(); if (!file_sum("/system/linux/system.new", s) || strcmp(s, R.linux_)) ok = 0, strcpy(why, "Linux could not be read back from the disk"); } if (!ok) remove_path("/system/linux/system.new"); return ok;
}
int web_running(void);
static int linux_swap(void) { char b[70]; if (web_running()) return 0; if (exists("/system/linux/system.ok") != 1) return 0; if (exists(IMG) == 1 && !remove_path(IMG)) return 0; if (!file_rename("/system/linux/system.ok", IMG)) return 0; { char *t = read_file("/system/linux/id.ok", 0); if (t) { snprintf(b, sizeof b, "%s", t); write_file(ID, b, strlen(b)); free(t); remove_path("/system/linux/id.ok"); } } return 1; }
void update_boot(void) { if (sys.readonly) return; if (linux_swap()) klog("update: Linux put in its place\n"); if (exists("/system/linux/system.new") == 1) remove_path("/system/linux/system.new"); }

static int install(const char *file) {                                           /* file: a pack that is here already, instead of the newest release */
    char u[400], why[200] = "", id[70] = "", name[32], note[60], dir[60], *t; Http r; Pack p; Snap *l; u8 *o = 0; size_t on; int i, n, max = 0, linux_ = 0, all = R.pack.size, ok, sm = sys.safemode, had = exists(IMG) == 1; u64 need;
    if (file) { size_t m; Item *k; const char *q; memset(&R, 0, sizeof R); if (!(t = read_file(file, &m))) { printf("%s cannot be read.\n", file); return 1; } ok = inflate_any((u8 *)t, m, &o, &on, 256 << 20, why, 160); free(t); p.d = o; p.n = on; if (!ok || !whole(&p)) { if (!why[0]) strcpy(why, "that is no pack of sildenOS"); goto no; }
        strcpy(R.version, "?"); if ((k = find(&p, "src/kernel/kernel.h"))) { for (i = 0; i + 14 < k->n && memcmp(k->d + i, "OS_VERSION \"", 12); i++); q = (char *)k->d + i + 12; if (i + 14 < k->n) for (n = 0; n < 20 && i + 12 + n < k->n && q[n] != '"'; n++) R.version[n] = q[n], R.version[n + 1] = 0; } }
    if (R.nparts && strlen(R.linux_) == 64) { if ((t = read_file(ID, 0))) { snprintf(id, 65, "%s", t); free(t); } else if (had) { set_status(C_TEXT, "Looking which Linux is on this disk ..."); redraw(); if (file_sum(IMG, id) && id[0]) write_file(ID, id, 64); } linux_ = strcmp(id, R.linux_) != 0; if (linux_) for (i = 0; i < R.nparts; i++) all += R.part[i].size; }
    fs_stat(); need = ((u64)(all - R.pack.size) + ((u64)40 << 20)); if (sys.disk_free < need) { printf(T_BAD "Not enough room: %d MB are needed, %d MB are free." T_TEXT " Delete an old snapshot first: snap delete <name>\n", (int)(need >> 20), (int)(sys.disk_free >> 20)); return 1; }
    if (file) goto here; printf("  fetching version %s, %d MB%s ...\n", R.version, (all + (1 << 19)) >> 20, linux_ ? " with a new Linux for Firefox" : ""); flush();
    snprintf(u, sizeof u, "%s/download/v%s/%s", from, R.version, R.pack.name); if (!fetch(u, &r, "Fetching sildenOS", 0, all, why)) goto no; if (!right(r.data, r.len, &R.pack)) { http_free(&r); strcpy(why, "it arrived damaged"); goto no; }
    ok = inflate_any((u8 *)r.data, r.len, &o, &on, 256 << 20, why, 160); http_free(&r); p.d = o; p.n = on; if (!ok || !whole(&p)) { if (!why[0]) strcpy(why, "it cannot be unpacked"); goto no; }
    if (linux_ && !linux_get(R.pack.size, all, why)) goto no;
here:
    /* from here on things change */
    printf("  checked. Writing it ...\n"); flush(); if (linux_ && web_running()) { web_goodbye(); web_halt(); } (*nobreak)++; sys.safemode = 0;
    n = snap_list(&l); for (i = 0; i < n; i++) if (!strncmp(l[i].name, "update", 6) && atoi(l[i].name + 6) > max) max = atoi(l[i].name + 6); if (n >= 0) free(l); snprintf(name, sizeof name, "update%d", max + 1); snprintf(note, sizeof note, "version %s%s", R.version, file ? ", from a file" : ""); snprintf(dir, sizeof dir, "/home/before-upgrade");
    remove_path(dir); ok = exists("/src") != 2 || copy_tree("/src", dir, 1); if (!ok) strcpy(why, "the disk is full"); else { Item *k = find(&p, "kernel.efi"); ok = write_file("/system/kernel.new", k->d, k->n) && remove_path("/src") && unpack(&p, "src/", "/src/") && snap_create(name, note, "/system/kernel.new", 0);
        if (ok) { size_t m; char f[100], *q; snprintf(f, sizeof f, "/system/snap/%s/kernel.efi", name); q = read_file(f, &m); k = find(&p, "kernel.efi"); ok = q && m == k->n && !memcmp(q, k->d, m); free(q); }
        if (ok) ok = set_default(name); if (!ok) { strcpy(why, "the disk is full or cannot be written"); remove_path("/src"); copy_tree(dir, "/src", 1); snprintf(u, sizeof u, "/system/snap/%s", name); remove_path(u); } }
    remove_path("/system/kernel.new");
    if (ok) { unpack(&p, "fonts/", "/system/fonts/"); unpack(&p, "firmware/", "/system/firmware/"); unpack(&p, "linux/", "/system/linux/"); keep_programs(); unpack(&p, "programs/", "/home/programs/"); boot_manager(&p);
        if (linux_ && write_file("/system/linux/id.ok", R.linux_, 64) && file_rename("/system/linux/system.new", "/system/linux/system.ok") && linux_swap() && !had) remove_path("/system/browser.cfg"); }
    sys.safemode = sm; (*nobreak)--; fs_stat(); if (!ok) goto no; free(o); set_status(C_OK, "Version %s is ready", R.version);
    printf(T_OK "Version %s is ready as snapshot %s." T_TEXT " Your files and settings stay; the old source is in %s.\nType " T_HI "reboot" T_TEXT " to start it. If it does not start, the PC goes back to %s by itself; " T_HI "rollback %s" T_TEXT " does it by hand.\n", R.version, name, dir, sys.snapshot, sys.snapshot); return 0;
no: free(o); remove_path("/system/linux/system.new"); set_status(C_TEXT, "Ready"); printf(T_BAD "The update stopped: %s." T_TEXT " Nothing was changed.\n", why); return 1;
}
int update_notify(void) { static int once; if (!once) once = 1, cfg(); return daily; }
int c_update(int c, char **v) {
    char why[200] = "", *a; int i, look = c > 1 && !strcmp(v[1], "check"); char file_[300], *file = 0; if (c == 3 && !strcmp(v[1], "file")) abs_path(file_, v[2]), file = file_;
    if (c > 2 && !strcmp(v[1], "notify")) { cfg(); daily = strcmp(v[2], "off") != 0; cfg_save(); printf(daily ? "sildenOS asks once a day whether there is a new version, and tells you when there is one.\n" : "sildenOS does not look for new versions by itself any more.\n"); return 0; }
    if (c > 1 && !look && !file) { printf("usage: update          is there a new version? Then it can be installed\n       update check    only look\n       update notify on | off    look once a day\n       update file <pack>        install a version that you have built elsewhere (tools/release.py makes the pack)\nTo keep your own changes in /src as a snapshot: " T_HI "build [note]" T_TEXT "\n"); return 1; }
    if (sys.installer) { printf("This is the USB stick. " T_HI "upgrade" T_TEXT " gives its version to an installed sildenOS; there, update gets newer ones from the internet.\n"); return 1; }
    if (file) { if (exists(file) != 1) { printf("There is no file %s.\n", file); return 1; } printf("This is version %s. The version in %s takes its place. Only install what you trust: nobody has checked it.\n", OS_VERSION, file); goto ask_; }
    printf("This is version %s. Looking for a newer one ...\n", OS_VERSION); flush(); if (!ask(why, "Looking for a new version")) { set_status(C_TEXT, "Ready"); printf(T_BAD "That did not work: %s." T_TEXT "\n", why); return 1; } set_status(C_TEXT, "Ready");
    if (newer(R.version, OS_VERSION) <= 0) { printf(T_OK "You have the newest version." T_TEXT "%s\n", src_diff(0) ? " (/src has your own changes; " T_HI "build" T_TEXT " keeps them as a snapshot.)" : ""); return 0; }
    printf("\n" T_HI "Version %s" T_TEXT " is out%s%s:\n", R.version, R.date[0] ? ", " : "", R.date); for (i = 0; i < R.nnotes; i++) printf("  - %s\n", R.notes[i]); printf("\n"); if (look) { printf("Type " T_HI "update" T_TEXT " to install it.\n"); return 0; }
ask_:
    if (sys.readonly) { printf("This is a read-only disc: nothing can be installed here.\n"); return 1; } if (ed_modified()) { printf(T_GW "The editor has unsaved changes: press F3 then Ctrl+S first." T_TEXT "\n"); return 1; }
    if (src_diff(0)) printf(T_GW "Your own changes in /src are not part of the new version." T_TEXT " They are kept in /home/before-upgrade.\n");
    a = read_line(T_HI "Install it now? (y/n) "); if (*a != 'y' && *a != 'Y') { printf("Nothing was changed.\n"); return 0; } return install(file);
}
/* once a day, quietly: only says that there is something */
void update_tick(void) {
    static u64 at; static HReq *q; static int ready; char u[400]; u64 t = ticks_ms(), w;
    if (q) { if (q->state != 2) return; if (q->ok && q->r.status == 200 && !q->r.error[0] && q->r.data && understand(q->r.data) && newer(R.version, OS_VERSION) > 0) { klog("update: version %s is out\n", R.version); notify(C_OK, "update", "New version", "sildenOS %s is out. Click here, or type update in the terminal", R.version); snprintf(told, sizeof told, "%s", R.version); cfg_save(); } http_drop(q); q = 0; return; }
    if (t < 60000 || t < at || sys.safemode || sys.installer || sys.readonly || locked || screen_hold) return; at = t + 60000; if (!ready) cfg(), ready = 1; w = (u64)js_wall_ms() / 1000; if (!daily || !net_online() || (w > last && w - last < 86400 && clock_known())) return;
    last = w; cfg_save(); snprintf(u, sizeof u, "%s/latest/download/update.txt", from); q = http_start(u, 0, 0, "*/*", H_NOCOOKIE | H_QUIET | H_LATER);
}
