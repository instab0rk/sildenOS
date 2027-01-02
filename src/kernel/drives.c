/* USB drives and SD cards: a drive that is plugged in is a folder in /usb a second later, called as the drive is. The firmware brings the driver for the plug and for FAT; exFAT, which larger drives have, is
 * exfat.c, and NTFS, which is only read, ntfs.c. The partitions of the drives inside the PC are left alone until one is added ("drives add"): then it is a folder in /drives, also after the next start.
 * fs.c asks here for everything in /usb and /drives (drive_path), so programs, FILES and commands use a drive like any other folder.
 * "eject" writes everything down and lets go. A drive that is pulled out without it is noticed within a second; a file is complete as soon as it is closed. Test: tests/vm/drives.py */
#include "kernel.h"
int disk_number(EFI_HANDLE dev);      /* install.c */
EFI_FILE *exfat_open(EFI_HANDLE dev, EFI_BLK *b, int *ro); void exfat_rest(EFI_FILE *root, int now); void exfat_shut(EFI_FILE *root); EFI_FILE *ntfs_open(EFI_HANDLE dev, EFI_BLK *b, int *dirty); void ntfs_shut(EFI_FILE *root); void notify(int col, const char *cmd, const char *title, const char *f, ...); EFI_FILE *open_root(EFI_HANDLE h);
typedef struct { EFI_HANDLE h; void *p; EFI_FILE *root; EFI_BLK *b; char name[40]; int ex, ro, in; u64 size; u8 id[16]; } Drive;      /* ex: 0 FAT, 1 exFAT, 2 NTFS. in: inside the PC; id: its partition */
static const char *const kind_[] = { "FAT", "exFAT", "NTFS" };
           /* p: the firmware's part that it was found with. When that is another one, or none, the drive is gone */
enum { MAXD = 8 }; static Drive dv[MAXD]; static struct { EFI_HANDLE h; void *p; int why; } known[48]; static int nk, off_, nraw; static EFI_HANDLE raw[48];      /* known: looked at already. raw: whole drives that the firmware was asked to look into */
static const EFI_GUID gb = G_BLK, gs = G_SFS, gd = G_DP, gi = G_FSINFO; static const char TRY[] = "/system/drives.try";

static int inside(const char *a) { return !strnicmp(a, "/usb", 4) && (!a[4] || a[4] == '/') ? 1 : !strnicmp(a, "/drives", 7) && (!a[7] || a[7] == '/') ? 2 : 0; }      /* 1: USB, 2: in the PC */
static void shut(Drive *d) { if (d->ex == 1) exfat_shut(d->root); else if (d->ex) ntfs_shut(d->root); }
static int alive(Drive *d) { return d->root && proto(d->h, d->ex ? gb : gs) == d->p; }
static void gone(Drive *d) { klog("drives: %s is gone\n", d->name); shut(d); memset(d, 0, sizeof *d); if (inside(sys.cwd)) strcpy(sys.cwd, "/home"); }      /* the firmware's own root folder went with its driver: closing it now could end badly */
/* 0: not about drives; 1: /usb or /drives itself; 2: a drive or something on it, and then rest is the path there, or r is 0 */
int own_view(const char *a, EFI_FILE **r, const char **rest);      /* home.c: our own two partitions */
int drive_path(const char *a, EFI_FILE **r, const char **rest, int *ro) {
    int i, n, in = inside(a); if (!in) return 0; *r = 0; *rest = ""; if (ro) *ro = 1; if (in == 2 && (i = own_view(a, r, rest))) return i; for (a += in == 2 ? 7 : 4; *a == '/'; a++); if (!*a) return 1; for (n = 0; a[n] && a[n] != '/'; n++);
    for (i = 0; i < MAXD; i++) if (dv[i].root && dv[i].in == in - 1 && !strnicmp(dv[i].name, a, n) && !dv[i].name[n]) { if (!alive(&dv[i])) { gone(&dv[i]); break; } *r = dv[i].root; *rest = a + n; if (ro) *ro = dv[i].ro; break; } return 2;
}
int drive_large(const char *a) { EFI_FILE *r; const char *q; int i; if (drive_path(a, &r, &q, 0) == 2) for (i = 0; i < MAXD; i++) if (r && dv[i].root == r) return dv[i].ex; return 0; }      /* files above 4 GB */
static int info(Drive *d, u64 *b) { u64 n = 640; return !EFI_ERR(d->root->GetInfo(d->root, (EFI_GUID *)&gi, &n, b)); }
/* number i of those that are there, on USB or (in) inside the PC. free_: ~0 when it does not say */
int drive_in(int in, int i, char *name, u64 *size, u64 *free_, int *ex, int *ro) {
    int k; u64 b[80]; for (k = 0; k < MAXD; k++) if (dv[k].root && dv[k].in == in && !i--) { if (!alive(&dv[k])) { gone(&dv[k]); return -1; } strcpy(name, dv[k].name); *size = dv[k].size; *ex = dv[k].ex; *ro = dv[k].ro; *free_ = info(&dv[k], b) ? ((EFI_FS_INFO *)b)->FreeSpace : ~(u64)0; return 1; } return 0;
}
/* and the disk that it is on */
int drive_disk(int in, int i) { int k; for (k = 0; k < MAXD; k++) if (dv[k].root && dv[k].in == in && !i--) return disk_number(dv[k].h); return 0; }
int drive_get(int i, char *name, u64 *size, u64 *free_, int *ex, int *ro) { return drive_in(0, i, name, size, free_, ex, ro); }
/* for Steam: number i of the drives in the PC with NTFS. name: at most 19 bytes and a 0 */
int drive_raw(int i, EFI_HANDLE *h, EFI_BLK **b, char *name) { int k, n; for (k = 0; k < MAXD; k++) if (dv[k].root && dv[k].in && dv[k].ex == 2 && alive(&dv[k]) && !i--) { *h = dv[k].h; *b = dv[k].b; memset(name, 0, 20); strcpy(name, "game-"); for (n = strlen(dv[k].name); n > 14 || (n && n < (int)strlen(dv[k].name) && (dv[k].name[n] & 0xC0) == 0x80); n--); memcpy(name + 5, dv[k].name, n); return 1; } return 0; }
int drive_space(const char *a, u64 *f) { EFI_FILE *r; const char *q; u64 b[80], n = sizeof b; if (drive_path(a, &r, &q, 0) == 2) { if (!r || EFI_ERR(r->GetInfo(r, (EFI_GUID *)&gi, &n, b))) return 0; *f = ((EFI_FS_INFO *)b)->FreeSpace; return 1; } { const char *h = a; int home_path(const char **), home_space(u64 *, u64 *); if (home_path(&h) && home_space(b, f)) return 1; } fs_stat(); *f = sys.disk_free; return 1; }

/* ---- looking for them ---- */
static int part_id(EFI_DP *p, u8 *id), wanted(const u8 *id), nwant = -1; static void let_go(Drive *d); static u64 looked;
static int is_usb(EFI_DP *p) { for (; p && p->Type != 0x7f && p->Len >= 4; p = (EFI_DP *)((u8 *)p + p->Len)) if (p->Type == 3 && (p->SubType == 5 || p->SubType == 15 || p->SubType == 16 || p->SubType == 26)) return 1; return 0; }      /* on a USB port, or an SD card */
static int upto(EFI_DP *d) { int n = 0; while (d->Type != 0x7f && d->Type != 4 && d->Len >= 4) n += d->Len, d = (EFI_DP *)((u8 *)d + d->Len); return n; }      /* without the partition */
static int own_disk(EFI_DP *p) { EFI_LOADED *li = proto(IH, (EFI_GUID)G_LOADED); EFI_DP *me = li ? proto(li->Device, gd) : 0; int n; return me && p && (n = upto(me)) == upto(p) && !memcmp(me, p, n); }      /* the one that sildenOS was started from */
static void call_it(Drive *d, const u16 *l) {
    char *o = d->name; int i, k; for (; l && *l && o - d->name < 26; l++) { if (*l < 32 || (*l < 128 && strchr("\\/:*?\"<>|'", *l))) continue; if (*l == ' ') *o++ = '-'; else if (*l < 0x80) *o++ = (char)*l; else if (*l < 0x800) *o++ = 0xC0 | *l >> 6, *o++ = 0x80 | (*l & 63); else *o++ = 0xE0 | *l >> 12, *o++ = 0x80 | (*l >> 6 & 63), *o++ = 0x80 | (*l & 63); }
    while (o > d->name && (o[-1] == '-' || o[-1] == '.')) o--; *o = 0; if (d->name[0] == '.' || !d->name[0] || !strcmp(d->name, "NO-NAME")) strcpy(d->name, d->in ? "DRIVE" : "USB"), o = d->name + strlen(d->name);
    if (d->in && !stricmp(d->name, "sildenOS")) { strcpy(d->name, "sildenOS-2"); o = d->name + 8; }      /* that is what ours is called */
    for (k = 2; k < 20; k++) { for (i = 0; i < MAXD && (&dv[i] == d || !dv[i].root || dv[i].in != d->in || stricmp(dv[i].name, d->name)); i++); if (i == MAXD) return; sprintf(o, "-%d", k); }
}
static void sized(char *o, u64 n) { if (n >> 30 >= 10) sprintf(o, "%d GB", (int)(n / 1000000000)); else if (n >> 20) sprintf(o, "%d MB", (int)(n / 1000000)); else sprintf(o, "%d KB", (int)(n / 1000)); }
static int fresh; static void welcome(Drive *d) {
    char s[24], c[60]; u64 b[80]; if (!d->ex) { d->ro = d->b && d->b->Media->ReadOnly; if (info(d, b)) d->ro |= ((EFI_FS_INFO *)b)->ReadOnly; } memset(b, 0, sizeof b); if (info(d, b)) { d->size = ((EFI_FS_INFO *)b)->VolSize; call_it(d, ((EFI_FS_INFO *)b)->Label); } else call_it(d, 0);
    sized(s, d->size); klog("drives: %s, %s, %s%s\n", d->name, s, kind_[d->ex], d->ro ? ", read-only" : ""); fresh = 1; if (d->in) return; snprintf(c, sizeof c, "open:/usb/%s", d->name); notify(C_OK, c, "USB drive", "%s, %s%s. A click opens it", d->name, s, d->ro ? ", can only be read" : "");
}
static const char *other(EFI_BLK *b) {                               /* what is on it, if it is something that we cannot read; "" for nothing much */
    static u8 *p; const char *r = ""; if (!p) p = page_alloc(8192); if (!p || b->Media->BlockSize > 4096 || EFI_ERR(b->Read(b, b->Media->MediaId, 0, 4096, p))) return ""; if (!memcmp(p + 3, "NTFS    ", 8)) r = "NTFS"; else if (!memcmp(p + 3, "EXFAT   ", 8)) r = "exFAT"; else if (*(u16 *)(p + 0x438) == 0xEF53) r = "ext4 (Linux)"; else if (!memcmp(p + 3, "-FVE-FS-", 8)) r = "BitLocker"; else if (!memcmp(p, "LUKS\xba\xbe", 6)) r = "LUKS"; return r;
}
void usb_guard(EFI_HANDLE h); static int seen(EFI_HANDLE h, void *p) { int i; for (i = 0; i < nk; i++) if (known[i].h == h && known[i].p == p) return 1; if (nk < 48) known[nk].h = h, known[nk++].p = p; return nk == 48; }
static void into(EFI_HANDLE h) { int note = !sys.readonly; if (note) write_file(TRY, "1\n", 2); BS->ConnectController(h, 0, 0, 1); if (note) remove_path(TRY); }      /* a firmware that never comes back from this must not do so at every start */
/* a firmware in a hurry starts only the drive that it starts from. The others are asked for once, when somebody wants to see them or one was added */
static void wake_(void) {
    static int done; EFI_GUID g = {0x4cf5b200,0x68b8,0x4ca5,{0x9e,0xec,0xb2,0x3e,0x3f,0x50,0x02,0x9a}}; EFI_HANDLE *h; u64 n = 0, i; if (done || off_) return; done = 1; if (EFI_ERR(BS->LocateHandleBuffer(2, &g, 0, &n, &h))) return;
    for (i = 0; i < n; i++) { struct { void *poll[2], *mem[2], *io[2]; EFI_STATUS (*Read)(void *, u32, u32, u64, void *); } *c = proto(h[i], g); EFI_DP *p = proto(h[i], gd), *me; EFI_LOADED *li = proto(IH, (EFI_GUID)G_LOADED); u32 id = 0; int l;
        if (!c || !p || EFI_ERR(c->Read(c, 2, 8, 1, &id)) || id >> 24 != 1) continue; l = upto(p); me = li ? proto(li->Device, gd) : 0; if (me && upto(me) >= l && !memcmp(me, p, l)) continue; klog("drives: asking the firmware for those at controller %x\n", id >> 8); into(h[i]); }
    BS->FreePool(h);
}
void drives_tick(void) {
    static int asked; u64 t = ticks_ms(), n = 0, i; EFI_HANDLE *h; int k, j; Drive *d; EFI_GUID g = gb, gu = {0x2B2F68D6,0x0CD2,0x44cf,{0x8E,0x8B,0xBB,0xA2,0x0B,0x1B,0x5B,0x75}}; extern int locked;
    if (sys.installer || sys.safemode || t < 3000 || (looked && t - looked < 1000) || locked) return; looked = t;
    if (!asked) { asked = 1; if (exists(TRY)) { off_ = 1; klog("drives: the firmware did not come back from a drive last time, so none are opened (drives on)\n"); } } if (off_) return; if (wanted((const u8 *)"no such partition") < 0 && nwant > 0) wake_();
    for (k = 0; k < MAXD; k++) if (dv[k].root) { if (!alive(&dv[k])) { set_status(C_GW, "%s was taken out", dv[k].name); gone(&dv[k]); } else if (dv[k].ex == 1) exfat_rest(dv[k].root, 0); }
    /* a drive that the firmware has seen, but did not give to its driver */
    if (!EFI_ERR(BS->LocateHandleBuffer(2, &gu, 0, &n, &h))) {
        for (k = 0; k < nraw; k++) { for (i = 0; i < n && h[i] != raw[k]; i++); if (i == n && !proto(raw[k], gb)) raw[k--] = raw[--nraw]; }
        for (i = 0; i < n; i++) { struct { void *a[4]; EFI_STATUS (*Dev)(void *, void *), (*Conf)(void *, void *), (*If)(void *, void *); } *u = proto(h[i], gu); static u8 f[288]; if (!u || proto(h[i], gb) || EFI_ERR(u->If(u, f)) || f[5] != 8) continue; for (k = 0; k < nraw && raw[k] != h[i]; k++); if (k == nraw && nraw < 48) { raw[nraw++] = h[i]; klog("drives: a drive without a driver\n"); into(h[i]); } } BS->FreePool(h);
    }
    if (EFI_ERR(BS->LocateHandleBuffer(2, &g, 0, &n, &h))) return;
    for (k = 0; k < nk; k++) { for (i = 0; i < n && h[i] != known[k].h; i++); if (i == n || proto(h[i], gb) != known[k].p) known[k--] = known[--nk]; }
    for (i = 0; i < n; i++) {
        EFI_BLK *b = proto(h[i], gb); EFI_DP *p = proto(h[i], gd); void *s; const char *what; int in; u8 id[16]; if (!b || !p || own_disk(p)) continue; in = !is_usb(p); if (in && (!part_id(p, id) || wanted(id) < 0)) continue;
        if (!b->Media->Present) {                                       /* a reader without a card: only asking tells whether one was put in. Not again when that takes long */
            static u8 *q; static int slow; u64 t0 = ticks_ms(); if (slow > 2 || b->Media->LogicalPartition || (t / 1000) % 3) continue; if (!q) q = page_alloc(4096); if (q && b->Media->BlockSize <= 4096) b->Read(b, b->Media->MediaId, 0, b->Media->BlockSize ? b->Media->BlockSize : 512, q); if (ticks_ms() - t0 > 60) slow++; if (!b->Media->Present) continue;
        }
        if (seen(h[i], b)) continue; usb_guard(h[i]); if (!b->Media->LogicalPartition) into(h[i]); s = proto(h[i], gs); for (j = 0; j < MAXD && dv[j].root; j++); if (j == MAXD) continue; d = &dv[j]; d->in = in; if (in) memcpy(d->id, id, 16);
        what = other(b);      /* some firmware has a driver for NTFS as well. On a real PC that one gave other data for the same place of a file when it was asked for alone, so NTFS is always read by ntfs.c */
        if (s && strcmp(what, "NTFS") && (d->root = open_root(h[i]))) { d->h = h[i]; d->p = s; d->b = b; welcome(d); continue; }
        if (!strcmp(what, "exFAT") && (d->root = exfat_open(h[i], b, &d->ro))) { d->h = h[i]; d->p = b; d->b = b; d->ex = 1; welcome(d); continue; }
        if (!strcmp(what, "NTFS") && (d->root = ntfs_open(h[i], b, &j))) { d->h = h[i]; d->p = b; d->b = b; d->ex = 2; d->ro = 1; if (j) klog("drives: Windows has not let go of the next one properly, or wants to repair it\n"); welcome(d); continue; } d->in = 0;
        if (*what) { klog("drives: one with %s\n", what); notify(C_GW, "", in ? "Drive" : "USB drive", strcmp(what, "exFAT") && strcmp(what, "NTFS") ? "This one has %s, which sildenOS cannot read. It reads FAT32, exFAT and NTFS" : "The %s on this one is damaged. Another PC may be able to repair it", what); }
    }
    BS->FreePool(h);
}
int drives_fresh(void) { int f = fresh; fresh = 0; return f; }
/* 0: done, otherwise what is wrong. What was on it is on the drive then */
const char *drive_eject(const char *name) {
    int i, ok = 1; Drive *d; for (i = 0; i < MAXD && !(dv[i].root && !dv[i].in && !stricmp(dv[i].name, name)); i++); if (i == MAXD) return "there is no such drive"; d = &dv[i]; if (!alive(d)) { gone(d); return 0; } if (inside(sys.cwd)) strcpy(sys.cwd, "/home");
    if (d->ex) shut(d); else { d->root->Flush(d->root); d->root->Close(d->root); ok = !EFI_ERR(BS->DisconnectController(d->h, 0, 0)); } d->b = proto(d->h, gb); if (d->b && EFI_ERR(d->b->Flush(d->b))) ok = 0; klog("drives: %s ejected\n", d->name); memset(d, 0, sizeof *d); return ok ? 0 : "something on it is still in use. Close the files that are open and wait a moment before you pull it out";
}
/* every disk writes down what it still has in its own memory: before the power goes (cpu.c) */
void disks_flush(void) { EFI_HANDLE *h = 0; u64 n = 0, i; EFI_BLK *b; if (EFI_ERR(BS->LocateHandleBuffer(2, &gb, 0, &n, &h))) return; for (i = 0; i < n; i++) if ((b = proto(h[i], gb)) && b->Media && b->Media->Present && !b->Media->LogicalPartition && !b->Media->ReadOnly) b->Flush(b); BS->FreePool(h); }
void drives_end(void) { int i; for (i = 0; i < MAXD; i++) if (dv[i].root && !dv[i].in) drive_eject(dv[i].name); else if (dv[i].root) let_go(&dv[i]); }
/* ---- the partitions inside the PC. One that was added is known by its number in the table of partitions, not by its place ---- */
static const char CFG[] = "/system/drives.cfg"; static u8 want_[MAXD][16];
static int part_id(EFI_DP *p, u8 *id) { for (; p && p->Type != 0x7f && p->Len >= 4; p = (EFI_DP *)((u8 *)p + p->Len)) if (p->Type == 4 && p->SubType == 1 && p->Len >= 42 && ((u8 *)p)[41] == 2) { memcpy(id, (u8 *)p + 24, 16); return 1; } return 0; }
static int wanted(const u8 *id) {
    int i, k; if (nwant < 0) { char *t = read_file(CFG, 0), *a = t; nwant = 0; while (a && (a = strstr(a, "add=")) && nwant < MAXD) { for (k = 0, a += 4; k < 32 && isxdigit((u8)a[k]); k++) { int x = tolower((u8)a[k]); x = x > '9' ? x - 'a' + 10 : x - '0'; want_[nwant][k / 2] = (u8)(k & 1 ? want_[nwant][k / 2] | x : x << 4); } if (k == 32) nwant++; } free(t); }
    for (i = 0; i < nwant; i++) if (!memcmp(want_[i], id, 16)) return i; return -1;
}
static int want_save(void) { char b[MAXD * 40 + 1]; int i, k, n = 0; b[0] = 0; for (i = 0; i < nwant; i++) { n += sprintf(b + n, "add="); for (k = 0; k < 16; k++) n += sprintf(b + n, "%02x", want_[i][k]); b[n++] = '\n'; b[n] = 0; } return write_file(CFG, b, n); }
static void let_go(Drive *d) { klog("drives: %s let go\n", d->name); if (d->ex) shut(d); else d->root->Flush(d->root), d->root->Close(d->root); memset(d, 0, sizeof *d); if (inside(sys.cwd)) strcpy(sys.cwd, "/home"); }
typedef struct { EFI_HANDLE h; u8 id[16]; char what[16], name[40]; u64 size; int at, sys_, disk, part; } Inner;      /* disk, part: its number, as 2.1: the first thing on disk 2. at: which of ours it is, or -1. sys_: a PC starts from it */
static const char *other(EFI_BLK *b);
static int inner(Inner *o, int max) {                                 /* those that somebody may want to see, in the order of the firmware */
    EFI_HANDLE *h; u64 n = 0, i; int k = 0, j; EFI_GUID g = gb; wake_(); if (EFI_ERR(BS->LocateHandleBuffer(2, &g, 0, &n, &h))) return 0;
    for (i = 0; i < n && k < max; i++) {
        EFI_BLK *b = proto(h[i], gb); EFI_DP *p = proto(h[i], gd); Inner *e = &o[k]; const char *w; if (!b || !p || !b->Media->Present || is_usb(p) || own_disk(p) || !part_id(p, e->id)) continue; e->h = h[i]; e->size = (b->Media->LastBlock + 1) * b->Media->BlockSize; e->name[0] = 0; e->sys_ = 0; for (j = 0; j < MAXD && !(dv[j].root && dv[j].in && !memcmp(dv[j].id, e->id, 16)); j++); e->at = j < MAXD ? j : -1;
        w = other(b); if (e->at >= 0) w = kind_[dv[j].ex], strcpy(e->name, dv[j].name); else if (!*w && proto(h[i], gs)) { EFI_FILE *r = open_root(h[i]), *x; static u16 efi[] = { 'E', 'F', 'I', 0 }; w = "FAT"; if (r) { if (!EFI_ERR(r->Open(r, &x, efi, 1, 0))) x->Close(x), e->sys_ = 1; r->Close(r); } }
        if (!*w || e->size < 64 << 20 || e->sys_) continue; snprintf(e->what, sizeof e->what, "%s", w); if (e->at < 0 && !strcmp(w, "NTFS")) { int z; EFI_FILE *r = ntfs_open(h[i], b, &z); u64 q[80], m = sizeof q; Drive t; memset(&t, 0, sizeof t); if (r) { t.in = 1; if (!EFI_ERR(r->GetInfo(r, (EFI_GUID *)&gi, &m, q))) call_it(&t, ((EFI_FS_INFO *)q)->Label); strcpy(e->name, t.name); ntfs_shut(r); } } e->disk = disk_number(h[i]); for (e->part = 1, j = 0; j < k; j++) e->part += o[j].disk == e->disk; k++;
    }
    BS->FreePool(h); return k;
}
static void inner_list(void) {
    static Inner e[24]; int i, n = inner(e, 24); char a[24]; if (!n) return; printf("\nInside this PC:\n");
    for (i = 0; i < n; i++) { sized(a, e[i].size); char nr[16]; sprintf(nr, "%d.%d", e[i].disk, e[i].part); printf(T_HI "  %-5s" T_TEXT "%-20s %8s  %-10s ", nr, e[i].name[0] ? e[i].name : "(no name)", a, e[i].what); if (e[i].at >= 0) printf(T_OK "/drives/%s" T_TEXT "%s\n", e[i].name, dv[e[i].at].ro ? T_SUB ", only read" T_TEXT : ""); else printf(T_SUB "%s" T_TEXT "\n", !strcmp(e[i].what, "NTFS") || !strcmp(e[i].what, "exFAT") || !strcmp(e[i].what, "FAT") ? "not added" : "cannot be read"); }
    printf(T_SUB "The number before the dot is that of the disk, as in the command disks. drives add 2.1 makes one a folder in /drives, drives remove 2.1 takes it away. What is on it stays as it is." T_TEXT "\n");
}
static void hex_id(char *o, const u8 *id) { int k; for (k = 0; k < 16; k++) sprintf(o + k * 2, "%02x", id[k]); }
/* for devices.c: how: 0 the disk of sildenOS, 1 on USB, 2 inside and in /drives, 3 inside and not there. id: "/name" on USB, the number of the partition inside */
int drives_all(int i, char *name, char *what, u64 *size, int *how, char *id) {
    static Inner e[24]; static int n; static u64 at; u64 s, f; int k, r, ex, ro; if (!i--) { u64 q[80], m = sizeof q; EFI_LOADED *li = proto(IH, (EFI_GUID)G_LOADED); EFI_BLK *b = li ? proto(li->Device, gb) : 0; (void)m; (void)q; strcpy(name, ""); strcpy(what, ""); strcpy(id, ""); *how = 0; *size = b ? (b->Media->LastBlock + 1) * b->Media->BlockSize : 0; return 1; }
    for (k = 0; (r = drive_get(k, name, &s, &f, &ex, &ro)); k++) if (r > 0 && !i--) { *size = s; strcpy(what, kind_[ex]); *how = 1; sprintf(id, "/%.30s", name); return 1; }
    if (!at || ticks_ms() - at > 5000) n = inner(e, 24), at = ticks_ms(); if (i >= n) return 0; for (k = 0, r = 0; k < MAXD; k++) if (dv[k].root && dv[k].in && !memcmp(dv[k].id, e[i].id, 16)) r = 1; snprintf(name, 40, "%s", e[i].name); strcpy(what, e[i].what); *size = e[i].size; *how = r ? 2 : 3; hex_id(id, e[i].id); return 1;
}
static int inner_set(int c, char **v) {
    static Inner e[24]; int n = inner(e, 24), i, k, add = v[1][0] == 'a'; if (sys.installer || sys.readonly) { printf("Not on this disk: it is read-only.\n"); return 1; } if (c < 3) { printf("Which one? The numbers: " T_HI "drives" T_TEXT "\n"); return 1; }
    i = -1; if (strlen(v[2]) < 6 && v[2][0] >= '1' && v[2][0] <= '9') { const char *q = strchr(v[2], '.'); int d = atoi(v[2]), p = q ? atoi(q + 1) : 0, m = 0; for (k = 0; k < n; k++) if (e[k].disk == d && (!q || e[k].part == p)) m++, i = k; if (m > 1) { printf("There is more than one thing on disk %d: %d.1 to %d.%d. " T_HI "drives" T_TEXT " shows what they are.\n", d, d, d, m); return 1; } if (!m) i = n; } if (i < 0) for (i = 0; i < n; i++) { char x[33]; hex_id(x, e[i].id); if (!strcmp(x, v[2])) break; } if (i < 0 || i >= n) for (i = 0; i < n && stricmp(e[i].name, v[2]); i++); if (i >= n) { printf("There is no drive %s in this PC. The numbers: " T_HI "drives" T_TEXT "\n", v[2]); return 1; } k = wanted(e[i].id);
    if (!add) { if (k < 0) { printf("It was not added.\n"); return 0; } memcpy(want_[k], want_[--nwant], 16); if (e[i].at >= 0) let_go(&dv[e[i].at]); want_save(); printf("%s is no longer in /drives. Nothing on it was changed.\n", e[i].name[0] ? e[i].name : "It"); return 0; }
    if (e[i].at >= 0) { printf("It is in /drives/%s already.\n", e[i].name); return 0; } if (k < 0) { if (nwant == MAXD) { printf("No more than %d can be added.\n", MAXD); return 1; } memcpy(want_[nwant++], e[i].id, 16); if (!want_save()) { nwant--; printf(T_BAD "The disk cannot be written." T_TEXT "\n"); return 1; } }
    for (k = 0; k < nk; k++) if (known[k].h == e[i].h) known[k--] = known[--nk];      /* it may have been looked at before */
    looked = 0; drives_tick(); for (k = 0; k < MAXD; k++) if (dv[k].root && dv[k].in && !memcmp(dv[k].id, e[i].id, 16)) { printf(T_OK "/drives/%s" T_TEXT " is there, also after the next start.%s\n", dv[k].name, dv[k].ro ? " sildenOS only reads it, and changes nothing on it." : ""); { char p[80]; int games_on(const char *); snprintf(p, sizeof p, "/drives/%s", dv[k].name); if (games_on(p)) printf("There are games of Steam on it: Steam shows them from its next start on.\n"); } return 0; }
    nwant--; want_save(); printf(T_BAD "It could not be opened: %s." T_TEXT "\n", !strcmp(e[i].what, "NTFS") || !strcmp(e[i].what, "exFAT") ? "it is damaged, or of a kind that sildenOS does not know" : "sildenOS cannot read what is on it"); return 1;
}
static int c_eject(int c, char **v) {
    int i, n = 0; const char *e; char name[40]; for (i = 0; i < MAXD; i++) if (dv[i].root && !dv[i].in) n++, strcpy(name, dv[i].name); if (c < 2 && n != 1) { printf(n ? "Which one? eject <name>, or eject all. The names: drives\n" : "There is no USB drive.\n"); return 1; }
    if (c > 1 && !stricmp(v[1], "all")) { for (i = 0; i < MAXD; i++) if (dv[i].root && !dv[i].in) drive_eject(dv[i].name); printf("All drives can be pulled out.\n"); return 0; } if (c > 1) snprintf(name, sizeof name, "%s", strrchr(v[1], '/') ? strrchr(v[1], '/') + 1 : v[1]);
    if ((e = drive_eject(name))) { printf(T_BAD "%s: %s" T_TEXT "\n", name, e); return 1; } printf(T_HI "%s" T_TEXT " can be pulled out.\n", name); return 0;
}
static int c_drives(int c, char **v) {
    int i, k = 0, ex, ro; char name[40], a[24], b[24]; u64 s, f; if (c > 1 && !strcmp(v[1], "on")) { remove_path(TRY); off_ = 0; printf("USB drives are opened when they are plugged in.\n"); return 0; }
    if (c > 1 && (!strcmp(v[1], "add") || !strcmp(v[1], "remove"))) return inner_set(c, v); if (c > 1) { printf("usage: drives [add <number> | remove <number> | on]\n"); return 1; }
    if (off_) { printf("USB drives are not opened: the last time, the PC's firmware did not come back from one. " T_HI "drives on" T_TEXT " tries again.\n"); return 1; }
    for (i = 0; (ex = drive_get(i, name, &s, &f, &ex, &ro)); i++) if (ex > 0) { drive_get(i, name, &s, &f, &ex, &ro); sized(a, s); if (f != ~(u64)0) sized(b, f); else strcpy(b, "?"); printf(T_HI "/usb/%-20s" T_TEXT " %8s, %s free  " T_SUB "%s%s" T_TEXT "\n", name, a, b, kind_[ex], ro ? ", read-only" : ""); k++; }
    if (k) printf(T_SUB "Before you pull one out: " T_HI "eject" T_SUB " <name>" T_TEXT "\n"); else printf("No USB drive is plugged in. One with FAT32, exFAT or NTFS gets a folder in /usb by itself.\n"); inner_list(); return 0;
}
void drives_init(void) { add_command("drives", "USB drives, and the drives in this PC: drives add makes one a folder in /drives", c_drives); add_command("eject", "before you pull out a USB drive: eject [<name> | all]", c_eject); }
