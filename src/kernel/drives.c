/* USB drives and SD cards: a drive that is plugged in is a folder in /usb a second later, called as the drive is. The firmware brings the driver for the plug and for FAT; exFAT, which larger drives have, is
 * exfat.c. fs.c asks here for everything in /usb (drive_root), so programs, FILES and commands use a drive like any other folder.
 * "eject" writes everything down and lets go. A drive that is pulled out without it is noticed within a second; a file is complete as soon as it is closed. Test: tests/vm/drives.py */
#include "kernel.h"
EFI_FILE *exfat_open(EFI_BLK *b, int *ro); void exfat_rest(EFI_FILE *root, int now); void exfat_shut(EFI_FILE *root); void notify(int col, const char *cmd, const char *title, const char *f, ...); EFI_FILE *open_root(EFI_HANDLE h);
typedef struct { EFI_HANDLE h; void *p; EFI_FILE *root; EFI_BLK *b; char name[40]; int ex, ro; u64 size; } Drive;      /* p: the firmware's part that it was found with. When that is another one, or none, the drive is gone */
enum { MAXD = 8 }; static Drive dv[MAXD]; static struct { EFI_HANDLE h; void *p; int why; } known[48]; static int nk, off_, nraw; static EFI_HANDLE raw[48];      /* known: looked at already. raw: whole drives that the firmware was asked to look into */
static const EFI_GUID gb = G_BLK, gs = G_SFS, gd = G_DP, gi = G_FSINFO; static const char TRY[] = "/system/drives.try";

static int alive(Drive *d) { return d->root && proto(d->h, d->ex ? gb : gs) == d->p; }
static void gone(Drive *d) { klog("drives: %s is gone\n", d->name); if (d->ex) exfat_shut(d->root); memset(d, 0, sizeof *d); if (!strnicmp(sys.cwd, "/usb/", 5)) strcpy(sys.cwd, "/home"); }      /* the firmware's own root folder went with its driver: closing it now could end badly */
static int inside(const char *a) { return !strnicmp(a, "/usb", 4) && (!a[4] || a[4] == '/'); }
/* 0: not about drives; 1: /usb itself; 2: a drive or something on it, and then rest is the path there, or r is 0 */
int drive_path(const char *a, EFI_FILE **r, const char **rest, int *ro) {
    int i, n; if (!inside(a)) return 0; *r = 0; *rest = ""; if (ro) *ro = 1; for (a += 4; *a == '/'; a++); if (!*a) return 1; for (n = 0; a[n] && a[n] != '/'; n++);
    for (i = 0; i < MAXD; i++) if (dv[i].root && !strnicmp(dv[i].name, a, n) && !dv[i].name[n]) { if (!alive(&dv[i])) { gone(&dv[i]); break; } *r = dv[i].root; *rest = a + n; if (ro) *ro = dv[i].ro; break; } return 2;
}
int drive_large(const char *a) { EFI_FILE *r; const char *q; int i; if (drive_path(a, &r, &q, 0) == 2) for (i = 0; i < MAXD; i++) if (r && dv[i].root == r) return dv[i].ex; return 0; }      /* files above 4 GB */
static int info(Drive *d, u64 *b) { u64 n = 640; return !EFI_ERR(d->root->GetInfo(d->root, (EFI_GUID *)&gi, &n, b)); }
/* number i of those that are there. free_: ~0 when it does not say */
int drive_get(int i, char *name, u64 *size, u64 *free_, int *ex, int *ro) {
    int k; u64 b[80]; for (k = 0; k < MAXD; k++) if (dv[k].root && !i--) { if (!alive(&dv[k])) { gone(&dv[k]); return -1; } strcpy(name, dv[k].name); *size = dv[k].size; *ex = dv[k].ex; *ro = dv[k].ro; *free_ = info(&dv[k], b) ? ((EFI_FS_INFO *)b)->FreeSpace : ~(u64)0; return 1; } return 0;
}
int drive_space(const char *a, u64 *f) { EFI_FILE *r; const char *q; u64 b[80], n = sizeof b; if (drive_path(a, &r, &q, 0) == 2) { if (!r || EFI_ERR(r->GetInfo(r, (EFI_GUID *)&gi, &n, b))) return 0; *f = ((EFI_FS_INFO *)b)->FreeSpace; return 1; } { const char *h = a; int home_path(const char **), home_space(u64 *, u64 *); if (home_path(&h) && home_space(b, f)) return 1; } fs_stat(); *f = sys.disk_free; return 1; }

/* ---- looking for them ---- */
static int is_usb(EFI_DP *p) { for (; p && p->Type != 0x7f && p->Len >= 4; p = (EFI_DP *)((u8 *)p + p->Len)) if (p->Type == 3 && (p->SubType == 5 || p->SubType == 15 || p->SubType == 16 || p->SubType == 26)) return 1; return 0; }      /* on a USB port, or an SD card */
static int upto(EFI_DP *d) { int n = 0; while (d->Type != 0x7f && d->Type != 4 && d->Len >= 4) n += d->Len, d = (EFI_DP *)((u8 *)d + d->Len); return n; }      /* without the partition */
static int own_disk(EFI_DP *p) { EFI_LOADED *li = proto(IH, (EFI_GUID)G_LOADED); EFI_DP *me = li ? proto(li->Device, gd) : 0; int n; return me && p && (n = upto(me)) == upto(p) && !memcmp(me, p, n); }      /* the one that sildenOS was started from */
static void call_it(Drive *d, const u16 *l) {
    char *o = d->name; int i, k; for (; l && *l && o - d->name < 26; l++) { if (*l < 32 || (*l < 128 && strchr("\\/:*?\"<>|'", *l))) continue; if (*l == ' ') *o++ = '-'; else if (*l < 0x80) *o++ = (char)*l; else if (*l < 0x800) *o++ = 0xC0 | *l >> 6, *o++ = 0x80 | (*l & 63); else *o++ = 0xE0 | *l >> 12, *o++ = 0x80 | (*l >> 6 & 63), *o++ = 0x80 | (*l & 63); }
    while (o > d->name && (o[-1] == '-' || o[-1] == '.')) o--; *o = 0; if (d->name[0] == '.' || !d->name[0] || !strcmp(d->name, "NO-NAME")) strcpy(d->name, "USB"), o = d->name + 3;
    for (k = 2; k < 20; k++) { for (i = 0; i < MAXD && (&dv[i] == d || !dv[i].root || stricmp(dv[i].name, d->name)); i++); if (i == MAXD) return; sprintf(o, "-%d", k); }
}
static void sized(char *o, u64 n) { if (n >> 30 >= 10) sprintf(o, "%d GB", (int)(n / 1000000000)); else if (n >> 20) sprintf(o, "%d MB", (int)(n / 1000000)); else sprintf(o, "%d KB", (int)(n / 1000)); }
static int fresh; static void welcome(Drive *d) {
    char s[24], c[60]; u64 b[80]; if (!d->ex) { d->ro = d->b && d->b->Media->ReadOnly; if (info(d, b)) d->ro |= ((EFI_FS_INFO *)b)->ReadOnly; } memset(b, 0, sizeof b); if (info(d, b)) { d->size = ((EFI_FS_INFO *)b)->VolSize; call_it(d, ((EFI_FS_INFO *)b)->Label); } else call_it(d, 0);
    sized(s, d->size); klog("drives: %s, %s, %s%s\n", d->name, s, d->ex ? "exFAT" : "FAT", d->ro ? ", read-only" : ""); snprintf(c, sizeof c, "open:/usb/%s", d->name); notify(C_OK, c, "USB drive", "%s, %s%s. A click opens it", d->name, s, d->ro ? ", can only be read" : ""); fresh = 1;
}
static const char *other(EFI_BLK *b) {                               /* what is on it, if it is something that we cannot read; "" for nothing much */
    static u8 *p; const char *r = ""; if (!p) p = page_alloc(8192); if (!p || b->Media->BlockSize > 4096 || EFI_ERR(b->Read(b, b->Media->MediaId, 0, 4096, p))) return ""; if (!memcmp(p + 3, "NTFS    ", 8)) r = "NTFS"; else if (!memcmp(p + 3, "EXFAT   ", 8)) r = "exFAT"; else if (*(u16 *)(p + 0x438) == 0xEF53) r = "ext4 (Linux)"; else if (!memcmp(p + 3, "-FVE-FS-", 8)) r = "BitLocker"; else if (!memcmp(p, "LUKS\xba\xbe", 6)) r = "LUKS"; return r;
}
void usb_guard(EFI_HANDLE h); static int seen(EFI_HANDLE h, void *p) { int i; for (i = 0; i < nk; i++) if (known[i].h == h && known[i].p == p) return 1; if (nk < 48) known[nk].h = h, known[nk++].p = p; return nk == 48; }
static void into(EFI_HANDLE h) { int note = !sys.readonly; if (note) write_file(TRY, "1\n", 2); BS->ConnectController(h, 0, 0, 1); if (note) remove_path(TRY); }      /* a firmware that never comes back from this must not do so at every start */
void drives_tick(void) {
    static u64 at; static int asked; u64 t = ticks_ms(), n = 0, i; EFI_HANDLE *h; int k, j; Drive *d; EFI_GUID g = gb, gu = {0x2B2F68D6,0x0CD2,0x44cf,{0x8E,0x8B,0xBB,0xA2,0x0B,0x1B,0x5B,0x75}}; extern int locked;
    if (sys.installer || sys.safemode || t < 3000 || t - at < 1000 || locked) return; at = t;
    if (!asked) { asked = 1; if (exists(TRY)) { off_ = 1; klog("drives: the firmware did not come back from a drive last time, so none are opened (drives on)\n"); } } if (off_) return;
    for (k = 0; k < MAXD; k++) if (dv[k].root) { if (!alive(&dv[k])) { set_status(C_GW, "%s was taken out", dv[k].name); gone(&dv[k]); } else if (dv[k].ex) exfat_rest(dv[k].root, 0); }
    /* a drive that the firmware has seen, but did not give to its driver */
    if (!EFI_ERR(BS->LocateHandleBuffer(2, &gu, 0, &n, &h))) {
        for (k = 0; k < nraw; k++) { for (i = 0; i < n && h[i] != raw[k]; i++); if (i == n && !proto(raw[k], gb)) raw[k--] = raw[--nraw]; }
        for (i = 0; i < n; i++) { struct { void *a[4]; EFI_STATUS (*Dev)(void *, void *), (*Conf)(void *, void *), (*If)(void *, void *); } *u = proto(h[i], gu); static u8 f[288]; if (!u || proto(h[i], gb) || EFI_ERR(u->If(u, f)) || f[5] != 8) continue; for (k = 0; k < nraw && raw[k] != h[i]; k++); if (k == nraw && nraw < 48) { raw[nraw++] = h[i]; klog("drives: a drive without a driver\n"); into(h[i]); } } BS->FreePool(h);
    }
    if (EFI_ERR(BS->LocateHandleBuffer(2, &g, 0, &n, &h))) return;
    for (k = 0; k < nk; k++) { for (i = 0; i < n && h[i] != known[k].h; i++); if (i == n || proto(h[i], gb) != known[k].p) known[k--] = known[--nk]; }
    for (i = 0; i < n; i++) {
        EFI_BLK *b = proto(h[i], gb); EFI_DP *p = proto(h[i], gd); void *s; const char *what; if (!b || !p || !is_usb(p) || own_disk(p)) continue;
        if (!b->Media->Present) {                                       /* a reader without a card: only asking tells whether one was put in. Not again when that takes long */
            static u8 *q; static int slow; u64 t0 = ticks_ms(); if (slow > 2 || b->Media->LogicalPartition || (t / 1000) % 3) continue; if (!q) q = page_alloc(4096); if (q && b->Media->BlockSize <= 4096) b->Read(b, b->Media->MediaId, 0, b->Media->BlockSize ? b->Media->BlockSize : 512, q); if (ticks_ms() - t0 > 60) slow++; if (!b->Media->Present) continue;
        }
        if (seen(h[i], b)) continue; usb_guard(h[i]); if (!b->Media->LogicalPartition) into(h[i]); s = proto(h[i], gs); for (j = 0; j < MAXD && dv[j].root; j++); if (j == MAXD) continue; d = &dv[j];
        if (s && (d->root = open_root(h[i]))) { d->h = h[i]; d->p = s; d->b = b; welcome(d); continue; }
        what = other(b); if (!strcmp(what, "exFAT") && (d->root = exfat_open(b, &d->ro))) { d->h = h[i]; d->p = b; d->b = b; d->ex = 1; welcome(d); continue; }
        if (*what) { klog("drives: one with %s\n", what); notify(C_GW, "", "USB drive", strcmp(what, "exFAT") ? "This one has %s, which sildenOS cannot read. It reads FAT32 and exFAT" : "The %s on this one is damaged. Another PC may be able to repair it", what); }
    }
    BS->FreePool(h);
}
int drives_fresh(void) { int f = fresh; fresh = 0; return f; }
/* 0: done, otherwise what is wrong. What was on it is on the drive then */
const char *drive_eject(const char *name) {
    int i, ok = 1; Drive *d; for (i = 0; i < MAXD && !(dv[i].root && !stricmp(dv[i].name, name)); i++); if (i == MAXD) return "there is no such drive"; d = &dv[i]; if (!alive(d)) { gone(d); return 0; } if (!strnicmp(sys.cwd, "/usb/", 5)) strcpy(sys.cwd, "/home");
    if (d->ex) exfat_shut(d->root); else { d->root->Flush(d->root); d->root->Close(d->root); ok = !EFI_ERR(BS->DisconnectController(d->h, 0, 0)); } d->b = proto(d->h, gb); if (d->b && EFI_ERR(d->b->Flush(d->b))) ok = 0; klog("drives: %s ejected\n", d->name); memset(d, 0, sizeof *d); return ok ? 0 : "something on it is still in use. Close the files that are open and wait a moment before you pull it out";
}
void drives_end(void) { int i; for (i = 0; i < MAXD; i++) if (dv[i].root) drive_eject(dv[i].name); }
static int c_eject(int c, char **v) {
    int i, n = 0; const char *e; char name[40]; for (i = 0; i < MAXD; i++) if (dv[i].root) n++, strcpy(name, dv[i].name); if (c < 2 && n != 1) { printf(n ? "Which one? eject <name>, or eject all. The names: drives\n" : "There is no USB drive.\n"); return 1; }
    if (c > 1 && !stricmp(v[1], "all")) { drives_end(); printf("All drives can be pulled out.\n"); return 0; } if (c > 1) snprintf(name, sizeof name, "%s", strrchr(v[1], '/') ? strrchr(v[1], '/') + 1 : v[1]);
    if ((e = drive_eject(name))) { printf(T_BAD "%s: %s" T_TEXT "\n", name, e); return 1; } printf(T_HI "%s" T_TEXT " can be pulled out.\n", name); return 0;
}
static int c_drives(int c, char **v) {
    int i, k = 0, ex, ro; char name[40], a[24], b[24]; u64 s, f; if (c > 1 && !strcmp(v[1], "on")) { remove_path(TRY); off_ = 0; printf("USB drives are opened when they are plugged in.\n"); return 0; }
    if (off_) { printf("USB drives are not opened: the last time, the PC's firmware did not come back from one. " T_HI "drives on" T_TEXT " tries again.\n"); return 1; }
    for (i = 0; (ex = drive_get(i, name, &s, &f, &ex, &ro)); i++) if (ex > 0) { drive_get(i, name, &s, &f, &ex, &ro); sized(a, s); if (f != ~(u64)0) sized(b, f); else strcpy(b, "?"); printf(T_HI "/usb/%-20s" T_TEXT " %8s, %s free  " T_SUB "%s%s" T_TEXT "\n", name, a, b, ex ? "exFAT" : "FAT", ro ? ", read-only" : ""); k++; }
    if (k) printf(T_SUB "Before you pull one out: " T_HI "eject" T_SUB " <name>" T_TEXT "\n"); else printf("No USB drive is plugged in. One with FAT32 or exFAT gets a folder in /usb by itself.\n"); return 0;
}
void drives_init(void) { add_command("drives", "the USB drives that are plugged in; each is a folder in /usb", c_drives); add_command("eject", "before you pull out a USB drive: eject [<name> | all]", c_eject); }
