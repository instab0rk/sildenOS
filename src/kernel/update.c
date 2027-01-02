/* "update": a newer sildenOS from the internet, without a USB stick.
 *
 * Every release on GitHub has, beside the ISO, a small text (update.txt) that says which version it is, what is new, and which files belong
 * to it with their sizes and SHA-256 sums; one file with sildenOS itself (the "pack": kernel, boot manager, source, fonts, firmware, programs);
 * the Linux behind the WEB tab in parts, which are only fetched when it is another one than on this disk; and in the same way the tools for
 * programmers (git, gcc, Python ...: "tools") and the Linux that Steam runs in ("steam old install"), only for who has installed them.
 * tools/release.py makes them.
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
#define TOOLS "/system/linux/tools.img"
#define TOOLS_ID "/system/linux/tools.id"
#define STEAM "/system/linux/steam.img"
#define GAMES "/system/linux/games.img"
#define GAMES_ID "/system/linux/games.id"
static const char CFG[] = "/system/update.cfg";
extern int *nobreak; long long js_wall_ms(void); int net_online(void); int web_running(void); void web_goodbye(void); void web_halt(void); int ed_modified(void); extern int locked, screen_hold;
int clock_known(void); int inflate_any(const u8 *in, size_t n, u8 **out, size_t *outn, size_t limit, char *why, int wn); EFI_FILE *file_open(const char *path, int write);
typedef struct { char name[100], sum[65]; int size; } Part;
static struct { char version[24], date[24], linux_[65], tools[65], steam[65], games[65], notes[12][260]; int nnotes, nparts, ntools, nsteam, ngames; Part pack, part[16], tool[16], steamp[32], game[16]; } R;
static char from[300]; static int daily = 1; static u64 last; static char told[24];

static int test_at, test_n;                                    /* only for tests/vm/steamput.py: from this MB on writing fails so many times, as if the firmware refused */
static void cfg(void) { char *t = read_file(CFG, 0), v[24]; strcpy(from, FROM); if (!t) return; cfg_get(t, "from", from, sizeof from); if (!from[0]) strcpy(from, FROM); if (cfg_get(t, "notify", v, 24)) daily = strcmp(v, "off") != 0; if (cfg_get(t, "last", v, 24)) last = strtoull(v, 0, 10); cfg_get(t, "told", told, sizeof told); if (cfg_get(t, "refuse", v, 24)) test_at = atoi(v), test_n = strchr(v, ',') ? atoi(strchr(v, ',') + 1) : 0; free(t); }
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
        if (!strncmp(l, "version=", 8)) snprintf(R.version, 24, "%s", l + 8); else if (!strncmp(l, "date=", 5)) snprintf(R.date, 24, "%s", l + 5); else if (!strncmp(l, "linux=", 6)) snprintf(R.linux_, 65, "%s", l + 6); else if (!strncmp(l, "tools=", 6)) snprintf(R.tools, 65, "%s", l + 6); else if (!strncmp(l, "steam=", 6)) snprintf(R.steam, 65, "%s", l + 6); else if (!strncmp(l, "games=", 6)) snprintf(R.games, 65, "%s", l + 6);
        else if (!strncmp(l, "note=", 5)) { if (R.nnotes < 12) snprintf(R.notes[R.nnotes++], 260, "%s", l + 5); } else if (!strncmp(l, "pack=", 5)) ok = ok && part(l + 5, &R.pack);
        else if (!strncmp(l, "part=", 5)) { if (R.nparts < 16) ok = part(l + 5, &R.part[R.nparts++]) && ok; else ok = 0; } else if (!strncmp(l, "toolpart=", 9)) { if (R.ntools < 16) ok = part(l + 9, &R.tool[R.ntools++]) && ok; else ok = 0; } else if (!strncmp(l, "gamepart=", 9)) { if (R.ngames < 16) ok = part(l + 9, &R.game[R.ngames++]) && ok; else ok = 0; } else if (!strncmp(l, "steampart=", 10)) { if (R.nsteam < 32) ok = part(l + 10, &R.steamp[R.nsteam++]) && ok; else ok = 0; } }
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
/* the images, 0 Linux, 1 the tools, 2 and 3 Steam's Linux, 4 what Steam needs without a virtual machine: a new one gets its name only when it is complete and right. "ok" is in between, for a power cut at the wrong moment (update_boot) */
static const struct { const char *img, *id, *new_, *ok, *idok, *what, *sum; const Part *part; const int *n; } im_[] = { { IMG, ID, "/system/linux/system.new", "/system/linux/system.ok", "/system/linux/id.ok", "Linux for Firefox", R.linux_, R.part, &R.nparts }, { TOOLS, TOOLS_ID, "/system/linux/tools.new", "/system/linux/tools.ok", "/system/linux/toolsid.ok", "the tools", R.tools, R.tool, &R.ntools },
    { STEAM, "/system/linux/steam.id", "/system/linux/steam.new", "/system/linux/steam.ok", "/system/linux/steamid.ok", "Linux for Steam", R.steam, R.steamp, &R.nsteam },
    { "/home/.steam/linux.img", "/home/.steam/linux.id", "/home/.steam/linux.new", "/home/.steam/linux.ok", "/home/.steam/linuxid.ok", "Linux for Steam", R.steam, R.steamp, &R.nsteam },
    { GAMES, GAMES_ID, "/system/linux/games.new", "/system/linux/games.ok", "/system/linux/gamesid.ok", "graphics for Steam", R.games, R.game, &R.ngames } };      /* there when the firmware cannot write it to its own partition: /home is written without the firmware's file system */
const char *steam_img(void) { return im_[exists(im_[3].img) == 1 ? 3 : 2].img; }
enum { IMAGES = 5 }; static int img_size(int k) { int i, s = 0; for (i = 0; i < *im_[k].n; i++) s += im_[k].part[i].size; return s; }
static int img_other(int k) { char was[70] = "", *t; if ((t = read_file(im_[k].id, 0))) snprintf(was, 65, "%s", t), free(t); return strcmp(was, im_[k].sum) != 0; }      /* the one on the disk is not that of the release */
/* One piece of a file, from an even place in the memory; when the firmware refuses, once more in small pieces. It says why: "full" is only one of the reasons */
static int refused_;
static int put_(EFI_FILE *f, u64 at, const u8 *d, u64 n, char *why) {
    static u8 *b; EFI_STATUS s = 0; int turn; if (!b && !(b = page_alloc(1 << 20))) { strcpy(why, "not enough memory"); return 0; }
    for (turn = 0; turn < 3; turn++) { u64 p = 0, step = turn ? 65536 : 1 << 20, w; if (turn) { f->Flush(f); BS->Stall(300000); if (EFI_ERR(f->SetPosition(f, at))) continue; }
        for (s = 0; p < n; p += step) { u64 k = n - p > step ? step : n - p; memcpy(b, d + p, w = k); if (test_n > 0 && at >> 20 >= (u64)test_at) test_n--, s = 0x8000000000000007ULL, w = 0; else s = file_rw(f, &w, b, 1); if (EFI_ERR(s) || w != k) { klog("update: the firmware wrote %d of %d bytes at %d MB, error %d, try %d\n", (int)w, (int)k, (int)((at + p) >> 20), (int)(s & 255), turn + 1); if (!EFI_ERR(s)) s = 1; break; } }
        if (p >= n) return 1; }
    refused_ = 1; if ((s & 255) == 11) strcpy(why, "the disk is full"); else snprintf(why, 160, "the firmware could not write to the disk at %d MB (error %d)", (int)(at >> 20), (int)(s & 255)); return 0;
}
static int image_get(int k, int done, int all, char *why) {
    Http r; char u[400], s[65], bar[40]; const char *new_ = im_[k].new_; const Part *q = im_[k].part; int i, ok = 1, n = *im_[k].n; u64 pos = 0; EFI_FILE *f; snprintf(bar, sizeof bar, "Fetching %s", im_[k].what); refused_ = 0; remove_path(new_); make_dir(k == 3 ? "/home/.steam" : "/system/linux"); if (!(f = file_open(new_, 1))) { strcpy(why, "the disk cannot be written"); return 0; }
    for (i = 0; i < n && ok; i++) { snprintf(u, sizeof u, "%s/download/v%s/%s", from, R.version, q[i].name); if (!fetch(u, &r, bar, done, all, why)) { ok = 0; break; } done += q[i].size;
        if (!right(r.data, r.len, &q[i])) { snprintf(why, 160, "%s arrived damaged", q[i].name); ok = 0; } else { size_t at = 0; while (at < r.len && ok) { u64 k = r.len - at > 1 << 20 ? 1 << 20 : r.len - at; ok = put_(f, pos, r.data + at, k, why); at += k; pos += k; } } http_free(&r); }
    if (EFI_ERR(f->Flush(f)) && ok) ok = 0, refused_ = 1, strcpy(why, "the firmware could not write the end of the file"); if (EFI_ERR(f->Close(f)) && ok) ok = 0, refused_ = 1, strcpy(why, "the firmware could not write the end of the file");
    if (ok) { set_status(C_TEXT, "Checking %s ...", im_[k].what); redraw(); if (!file_sum(new_, s) || strcmp(s, im_[k].sum)) ok = 0, snprintf(why, 160, "%s could not be read back from the disk", im_[k].what); } if (!ok) remove_path(new_); return ok;
}
int web_running(void), lx_terms_on(int busy); void claude_rest(void);
static int image_swap(int k) { char b[70]; if (web_running() || lx_terms_on(0)) return 0; if (exists(im_[k].ok) != 1) return 0; claude_rest(); if (exists(im_[k].img) == 1 && !remove_path(im_[k].img)) return 0; if (!file_rename(im_[k].ok, im_[k].img)) return 0; { char *t = read_file(im_[k].idok, 0); if (t) { snprintf(b, sizeof b, "%s", t); write_file(im_[k].id, b, strlen(b)); free(t); remove_path(im_[k].idok); } } return 1; }
static int image_put(int k) { return write_file(im_[k].idok, im_[k].sum, 64) && file_rename(im_[k].new_, im_[k].ok) && image_swap(k); }
void update_boot(void) { int k; if (sys.readonly) return; for (k = 0; k < IMAGES; k++) { if (image_swap(k)) klog("update: %s put in place\n", im_[k].what); if (exists(im_[k].new_) == 1) remove_path(im_[k].new_); } }

static int install(const char *file) {                                           /* file: a pack that is here already, instead of the newest release */
    char u[400], why[200] = "", id[70] = "", name[32], note[60], dir[60], *t; Http r; Pack p; Snap *l; u8 *o = 0; size_t on; int i, n, max = 0, linux_ = 0, new_[IMAGES] = { 0 }, k, all = R.pack.size, ok, sm = sys.safemode, had = exists(IMG) == 1; u64 need;
    if (file) { size_t m; Item *k; const char *q; memset(&R, 0, sizeof R); if (!(t = read_file(file, &m))) { printf("%s cannot be read.\n", file); return 1; } ok = inflate_any((u8 *)t, m, &o, &on, 256 << 20, why, 160); free(t); p.d = o; p.n = on; if (!ok || !whole(&p)) { if (!why[0]) strcpy(why, "that is no pack of sildenOS"); goto no; }
        strcpy(R.version, "?"); if ((k = find(&p, "src/kernel/kernel.h"))) { for (i = 0; i + 14 < k->n && memcmp(k->d + i, "OS_VERSION \"", 12); i++); q = (char *)k->d + i + 12; if (i + 14 < k->n) for (n = 0; n < 20 && i + 12 + n < k->n && q[n] != '"'; n++) R.version[n] = q[n], R.version[n + 1] = 0; } }
    if (R.nparts && strlen(R.linux_) == 64) { if ((t = read_file(ID, 0))) { snprintf(id, 65, "%s", t); free(t); } else if (had) { set_status(C_TEXT, "Looking which Linux is on this disk ..."); redraw(); if (file_sum(IMG, id) && id[0]) write_file(ID, id, 64); } linux_ = strcmp(id, R.linux_) != 0; new_[0] = linux_; if (linux_) all += img_size(0); }
    for (k = 1; k < IMAGES; k++) if (exists(im_[k].img) == 1 && *im_[k].n && strlen(im_[k].sum) == 64 && img_other(k)) new_[k] = 1, all += img_size(k);
    fs_stat(); need = ((u64)(all - R.pack.size) + ((u64)40 << 20)); if (sys.disk_free < need) { printf(T_BAD "Not enough room: %d MB are needed, %d MB are free." T_TEXT " Delete an old snapshot first: snap delete <name>\n", (int)(need >> 20), (int)(sys.disk_free >> 20)); return 1; }
    if (file) goto here; printf("  fetching version %s, %d MB", R.version, (all + (1 << 19)) >> 20); { static const char *const say[] = { "a new Linux for Firefox", "new tools", "a new Linux for Steam", "a new Linux for Steam", "new graphics for Steam" }; for (n = k = 0; k < IMAGES; k++) if (new_[k]) printf("%s %s", n++ ? " and" : " with", say[k]); } printf(" ...\n"); flush();
    snprintf(u, sizeof u, "%s/download/v%s/%s", from, R.version, R.pack.name); if (!fetch(u, &r, "Fetching sildenOS", 0, all, why)) goto no; if (!right(r.data, r.len, &R.pack)) { http_free(&r); strcpy(why, "it arrived damaged"); goto no; }
    ok = inflate_any((u8 *)r.data, r.len, &o, &on, 256 << 20, why, 160); http_free(&r); p.d = o; p.n = on; if (!ok || !whole(&p)) { if (!why[0]) strcpy(why, "it cannot be unpacked"); goto no; }
    for (n = R.pack.size, k = 0; k < IMAGES; k++) if (new_[k]) { if (!image_get(k, n, all, why)) goto no; n += img_size(k); }
here:
    /* from here on things change */
    { void ask_settle(void); ask_settle(); }
    printf("  checked. Writing it ...\n"); flush(); if ((new_[0] || new_[1] || new_[2] || new_[4]) && web_running()) { web_goodbye(); web_halt(); } (*nobreak)++; sys.safemode = 0;
    n = snap_list(&l); for (i = 0; i < n; i++) if (!strncmp(l[i].name, "update", 6) && atoi(l[i].name + 6) > max) max = atoi(l[i].name + 6); if (n >= 0) free(l); snprintf(name, sizeof name, "update%d", max + 1); snprintf(note, sizeof note, "version %s%s", R.version, file ? ", from a file" : ""); snprintf(dir, sizeof dir, "/home/before-upgrade");
    remove_path(dir); ok = exists("/src") != 2 || copy_tree("/src", dir, 1); if (!ok) strcpy(why, "the disk is full"); else { Item *k = find(&p, "kernel.efi"); ok = write_file("/system/kernel.new", k->d, k->n) && remove_path("/src") && unpack(&p, "src/", "/src/") && snap_create(name, note, "/system/kernel.new", 0);
        if (ok) { size_t m; char f[100], *q; snprintf(f, sizeof f, "/system/snap/%s/kernel.efi", name); q = read_file(f, &m); k = find(&p, "kernel.efi"); ok = q && m == k->n && !memcmp(q, k->d, m); free(q); }
        if (ok) ok = set_default(name); if (!ok) { strcpy(why, "the disk is full or cannot be written"); remove_path("/src"); copy_tree(dir, "/src", 1); snprintf(u, sizeof u, "/system/snap/%s", name); remove_path(u); { void home_snap_gone(const char *d); home_snap_gone(u); } } }
    remove_path("/system/kernel.new");
    if (ok) { unpack(&p, "fonts/", "/system/fonts/"); unpack(&p, "firmware/", "/system/firmware/"); unpack(&p, "linux/", "/system/linux/"); keep_programs(); unpack(&p, "programs/", "/home/programs/"); boot_manager(&p);
        if (linux_ && image_put(0) && !had) remove_path("/system/browser.cfg"); for (k = 1; k < IMAGES; k++) if (new_[k]) image_put(k); }
    sys.safemode = sm; (*nobreak)--; fs_stat(); if (!ok) goto no; free(o); set_status(C_OK, "Version %s is ready", R.version);
    printf(T_OK "Version %s is ready as snapshot %s." T_TEXT " Your files and settings stay; the old source is in %s.\nType " T_HI "reboot" T_TEXT " to start it. If it does not start, the PC goes back to %s by itself; " T_HI "rollback %s" T_TEXT " does it by hand.\n", R.version, name, dir, sys.snapshot, sys.snapshot); return 0;
no: free(o); for (k = 0; k < IMAGES; k++) remove_path(im_[k].new_); set_status(C_TEXT, "Ready"); printf(T_BAD "The update stopped: %s." T_TEXT " Nothing was changed.\n", why); return 1;
}
/* ---- tools: git, a compiler, Python and more, made for Linux, in an image of their own that lies over Firefox' (lxfs.c, sqfs.c). linux/tools.sh makes it ---- */
int lx_run(const char *path, int argc, char **argv);
static const char *const tool_names[] = { "git", "gcc", "cc", "g++", "c++", "cpp", "make", "python3", "ld", "as", "ar", "nm", "objdump", "objcopy", "readelf", "strip", "patch", "ssh", "ssh-keygen", "scp", "less", "xz", "xorriso", "sgdisk", 0 };
int tool_name(const char *s) { int i; for (i = 0; tool_names[i]; i++) if (!strcmp(s, tool_names[i])) return 1; return 0; }
static int tools_there(void) { return exists(TOOLS) == 1 && exists(IMG) == 1; }
/* typed like a command of sildenOS: git clone ... */
int tool_run(int c, char **v) { int c_lx(int c, char **v); char *a[66]; int i; if (!tools_there()) { printf("%s comes with the tools for programmers: type " T_HI "tools install" T_TEXT ".\n", v[0]); return 1; } a[0] = "lx"; for (i = 0; i < c && i < 64; i++) a[i + 1] = v[i]; a[i + 1] = 0; return c_lx(i + 1, a); }
int gpu_hinders(void); int c_tools(int c, char **v) {
    char u[400], why[200] = "", *a; Http r; int i, ok, all = 0, there = tools_there(); u64 need; const char *w = c > 1 ? v[1] : "";
    if (!strcmp(w, "remove")) { if (exists(TOOLS) != 1) { printf("The tools are not installed.\n"); return 0; } if (web_running() || lx_terms_on(0)) { printf("Close Firefox (" T_HI "browser close" T_TEXT ") and the programs in other terminals first.\n"); return 1; } claude_rest(); ok = remove_path(TOOLS); remove_path(TOOLS_ID); fs_stat(); printf(ok ? "The tools are gone. What you made with them in /home stays.\n" : T_BAD "That did not work." T_TEXT "\n"); return !ok; }
    if (strcmp(w, "install")) { if (there) printf(T_OK "The tools are installed." T_TEXT " Type them like any command, or " T_HI "lx" T_TEXT " for a shell with all of them:\n  "); else printf("With " T_HI "tools install" T_TEXT " this PC can build programs for Linux, and sildenOS itself:\n  "); for (i = 0; tool_names[i]; i++) printf("%s%s", tool_names[i], tool_names[i + 1] ? " " : "\n"); printf("They see /home, not the rest of sildenOS. " T_HI "tools remove" T_TEXT " deletes them.\n"); return 0; }
    if (gpu_hinders()) return 1; if (sys.installer || sys.readonly) { printf("Tools can only be installed on an installed sildenOS.\n"); return 1; } if (exists(IMG) != 1) { printf("They need the programs that come with Firefox: type " T_HI "firefox install" T_TEXT ".\n"); return 1; }
    cfg(); snprintf(u, sizeof u, "%s/download/v%s/update.txt", from, OS_VERSION); if (!fetch(u, &r, "Looking for the tools", 0, 0, why)) goto no; ok = understand(r.data); http_free(&r); if (!ok || !R.ntools || strlen(R.tools) != 64) { strcpy(why, "this version has no tools"); goto no; }
    if (there && (a = read_file(TOOLS_ID, 0))) { ok = !strncmp(a, R.tools, 64); free(a); if (ok) { set_status(C_TEXT, "Ready"); printf(T_OK "The tools are installed, and up to date." T_TEXT "\n"); return 0; } }
    /* they were made to lie over exactly this image */
    if ((a = read_file(ID, 0))) { snprintf(u, 65, "%s", a); free(a); } else if (!file_sum(IMG, u)) u[0] = 0; if (strcmp(u, R.linux_)) { strcpy(why, "the Linux for Firefox on this disk is another one than that of this version; update first"); goto no; }
    for (i = 0; i < R.ntools; i++) all += R.tool[i].size; fs_stat(); need = (u64)all + ((u64)40 << 20); if (sys.disk_free < need) { snprintf(why, sizeof why, "%d MB are needed, %d MB are free", (int)(need >> 20), (int)(sys.disk_free >> 20)); goto no; }
    printf("  fetching %d MB ...\n", (all + (1 << 19)) >> 20); flush(); if (!image_get(1, 0, all, why)) goto no; if (there && web_running()) { web_goodbye(); web_halt(); } if (!image_put(1)) { if (exists(im_[1].ok) == 1) { set_status(C_TEXT, "Ready"); printf("They will be there after the next start.\n"); return 0; } strcpy(why, "the disk cannot be written"); goto no; }
    fs_stat(); set_status(C_OK, "The tools are ready"); printf(T_OK "The tools are ready." T_TEXT " Try " T_HI "git clone https://github.com/instab0rk/sildenOS" T_TEXT " in /home/projects. " T_HI "tools" T_TEXT " lists them.\n"); return 0;
no: set_status(C_TEXT, "Ready"); printf(T_BAD "The tools were not installed: %s." T_TEXT "\n", why); return 1;
}
/* what "steam" needs besides Firefox' Linux (linux/games.sh). It was made to lie over exactly that one. 1: it is there */
int games_get(void) {
    char u[400], why[200] = "", *a; Http r; int ok, all, there = exists(GAMES) == 1; u64 need;
    if (exists(IMG) != 1) { printf("It needs the programs that come with Firefox: type " T_HI "firefox install" T_TEXT ".\n"); return 0; }
    cfg(); snprintf(u, sizeof u, "%s/download/v%s/update.txt", from, OS_VERSION); if (!fetch(u, &r, "Looking for the graphics", 0, 0, why)) goto no; ok = understand(r.data); http_free(&r); if (!ok || !R.ngames || strlen(R.games) != 64) { strcpy(why, "this version has none"); goto no; }
    if (there && !img_other(4)) { set_status(C_TEXT, "Ready"); return 1; }
    if (exists(im_[4].ok) == 1) { int web_still(void), web_awake(void); if (web_still() && !web_awake()) web_goodbye(), web_halt(); if (image_swap(4)) { set_status(C_TEXT, "Ready"); return 1; } }      /* fetched before, when something was in the way */
    if ((a = read_file(ID, 0))) { snprintf(u, 65, "%s", a); free(a); } else if (!file_sum(IMG, u)) u[0] = 0; if (strcmp(u, R.linux_)) { strcpy(why, "the Linux for Firefox on this disk is another one than that of this version; update first"); goto no; }
    all = img_size(4); fs_stat(); need = (u64)all + ((u64)40 << 20); if (sys.disk_free < need) { snprintf(why, sizeof why, "%d MB are needed, %d MB are free", (int)(need >> 20), (int)(sys.disk_free >> 20)); goto no; }
    printf("  fetching the graphics for Steam, %d MB ...\n", (all + (1 << 19)) >> 20); flush(); if (!image_get(4, 0, all, why)) goto no;
    { int web_still(void), web_awake(void); if (web_still() && !web_awake()) web_goodbye(), web_halt(); }      /* Firefox that waits in the background, to open quickly */
    if (!image_put(4)) { if (exists(im_[4].ok) == 1) { set_status(C_TEXT, "Ready"); printf("It is fetched. Close Firefox, Discord and the programs in other terminals, then type " T_HI "steam" T_TEXT " again.\n"); return 0; } strcpy(why, "the disk cannot be written"); goto no; }
    fs_stat(); set_status(C_TEXT, "Ready"); return 1;
no: set_status(C_TEXT, "Ready"); printf(T_BAD "The graphics for Steam were not installed: %s." T_TEXT "\n", why); return 0;
}
/* ---- "steam old install" (linux.c): the Linux that Steam runs in, made by linux/steam.sh. Its kernel comes with sildenOS ---- */
int steam_get(void) {
    char u[400], why[200] = ""; Http r; int ok, all, at = exists(im_[3].img) == 1 ? 3 : 2, there = exists(im_[at].img) == 1; u64 need, ht, hf; int home_space(u64 *, u64 *);
    cfg(); snprintf(u, sizeof u, "%s/download/v%s/update.txt", from, OS_VERSION); if (!fetch(u, &r, "Looking for Steam's Linux", 0, 0, why)) goto no; ok = understand(r.data); http_free(&r); if (!ok || !R.nsteam || strlen(R.steam) != 64) { strcpy(why, "this version has none"); goto no; }
    if (there && !img_other(at)) { set_status(C_TEXT, "Ready"); printf(T_OK "It is installed, and up to date." T_TEXT " " T_HI "steam old" T_TEXT " opens it.\n"); return 1; }
    all = img_size(2); fs_stat(); need = (u64)all + ((u64)40 << 20); if (at == 2 && sys.disk_free < need) { snprintf(why, sizeof why, "%d MB are needed, %d MB are free", (int)(need >> 20), (int)(sys.disk_free >> 20)); goto no; }
    printf("  fetching %d MB ...\n", (all + (1 << 19)) >> 20); flush();
    if (!image_get(at, 0, all, why)) { if (!refused_ || at == 3 || !home_space(&ht, &hf) || hf < need) goto no; printf(T_GW "  %s" T_TEXT ", so it is put on /home. Once more ...\n", why); flush(); at = 3; if (!image_get(at, 0, all, why)) goto no; }
    if (!image_put(at)) { if (exists(im_[at].ok) == 1) { set_status(C_TEXT, "Ready"); printf("It will be there after the next start.\n"); return 1; } strcpy(why, "the disk cannot be written"); goto no; }
    fs_stat(); set_status(C_OK, "Steam is ready"); return 1;
no: set_status(C_TEXT, "Ready"); printf(T_BAD "Steam was not installed: %s." T_TEXT "\n", why); return 0;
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
    if (gpu_hinders()) return 1; if (sys.readonly) { printf("This is a read-only disc: nothing can be installed here.\n"); return 1; } if (ed_modified()) { printf(T_GW "The editor has unsaved changes: press F3 then Ctrl+S first." T_TEXT "\n"); return 1; }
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
