/* Installer: lists disks, writes GPT + FAT32, copies the system, registers it with the firmware. */
#include "kernel.h"
extern int *nobreak; int home_new(EFI_HANDLE dev), home_open(EFI_HANDLE dev); void home_close(void); int copy_here(EFI_FILE *from, const char *src, const char *b), copy_out(const char *src, EFI_FILE *to, const char *dst); extern EFI_FILE *home_root; u64 rdtsc_(void);
typedef struct { EFI_HANDLE h; EFI_BLK *b; EFI_DP *dp; char bus[12], model[44], parts[60]; u64 bytes; int self; } Disk;
static Disk dk[32]; static int nd;

static int dp_len(EFI_DP *d) { int n = 0; while (d->Type != 0x7f && d->Len >= 4) { n += d->Len; d = (EFI_DP *)((u8 *)d + d->Len); } return n; }
static void trim(char *s) { int n = strlen(s), i = 0; while (n && s[n - 1] == ' ') s[--n] = 0; while (s[i] == ' ') i++; if (i) memmove(s, s + i, n - i + 1); }

static void nvme_model(Disk *d) {
    EFI_GUID g = G_NVME; EFI_DP *p = d->dp; EFI_HANDLE h; u8 *buf;
    struct { void *Mode; EFI_STATUS (*Pass)(void *, u32, void *, EFI_EVENT); } *nv;
    struct { u32 op; u8 flags; u8 pad[3]; u32 nsid, c2, c3, c10, c11, c12, c13, c14, c15; } cmd; u32 comp[4];
    struct { u64 timeout; void *data; u32 len; void *meta; u32 mlen; u8 q; void *cmd, *comp; } pk;
    if (EFI_ERR(BS->LocateDevicePath(&g, &p, &h)) || !(nv = proto(h, g))) return;
    buf = page_alloc(4096); memset(&cmd, 0, sizeof cmd); memset(&pk, 0, sizeof pk);
    cmd.op = 6; cmd.flags = 4; cmd.c10 = 1; pk.timeout = 10000000; pk.data = buf; pk.len = 4096; pk.cmd = &cmd; pk.comp = comp;
    if (!EFI_ERR(nv->Pass(nv, 0, &pk, 0))) { memcpy(d->model, buf + 24, 40); d->model[40] = 0; }
    page_free(buf, 4096);
}
static void describe(Disk *d) {
    EFI_DP *p; EFI_DISKINFO *di; u32 bs = d->b->Media->BlockSize; int i; u8 *b; static const u8 esp[4] = { 0x28, 0x73, 0x2A, 0xC1 }, ms[4] = { 0xA2, 0xA0, 0xD0, 0xEB }, lx[4] = { 0xAF, 0x3D, 0xC6, 0x0F };
    strcpy(d->bus, "disk");
    for (p = d->dp; p->Type != 0x7f && p->Len >= 4; p = (EFI_DP *)((u8 *)p + p->Len)) if (p->Type == 3) { int s = p->SubType; strcpy(d->bus, s == 23 ? "NVMe" : s == 18 ? "SATA" : s == 5 ? "USB" : s == 1 ? "IDE" : s == 2 ? "SCSI" : s == 26 ? "SD" : s == 29 ? "eMMC" : d->bus); }
    if (!strcmp(d->bus, "NVMe")) nvme_model(d);
    else if ((!strcmp(d->bus, "SATA") || !strcmp(d->bus, "IDE")) && (di = proto(d->h, (EFI_GUID)G_DISKINFO))) {
        u8 *id = page_alloc(4096); u32 n = 512;
        if (!EFI_ERR(di->Identify(di, id, &n))) { for (i = 0; i < 40; i += 2) d->model[i] = id[54 + i + 1], d->model[i + 1] = id[54 + i]; d->model[40] = 0; }
        page_free(id, 4096);
    }
    else if ((di = proto(d->h, (EFI_GUID)G_DISKINFO))) {                  /* USB and SCSI: vendor + product */
        u8 *q = page_alloc(4096); u32 n = 96; memset(q, 0, 4096);
        if (!EFI_ERR(di->Inquiry(di, q, &n))) memcpy(d->model, q + 8, 24), d->model[24] = 0;
        page_free(q, 4096);
    }
    trim(d->model); if (!d->model[0]) strcpy(d->model, "(no name)");
    b = page_alloc(16384 + 8192); strcpy(d->parts, "empty");
    if (!EFI_ERR(d->b->Read(d->b, d->b->Media->MediaId, 0, 8192, b))) {
        if (!memcmp(b + bs, "EFI PART", 8)) {
            u64 lba = *(u64 *)(b + bs + 72); u32 sz = *(u32 *)(b + bs + 84); int nms = 0, nlx = 0, nsp = 0, no = 0; d->parts[0] = 0;
            if (sz >= 128 && !EFI_ERR(d->b->Read(d->b, d->b->Media->MediaId, lba, 16384, b))) for (i = 0; i < (int)(16384 / sz); i++) { u8 *e = b + i * sz; if (!*(u32 *)e) continue; if (!memcmp(e, esp, 4)) nsp++; else if (!memcmp(e, ms, 4)) nms++; else if (!memcmp(e, lx, 4)) nlx++; else no++; }
            if (nms) sprintf(d->parts + strlen(d->parts), "Windows/data x%d ", nms); if (nlx) sprintf(d->parts + strlen(d->parts), "Linux x%d ", nlx); if (nsp) sprintf(d->parts + strlen(d->parts), "EFI x%d ", nsp); if (no) sprintf(d->parts + strlen(d->parts), "other x%d", no);
            if (!d->parts[0]) strcpy(d->parts, "GPT, no partitions");
        } else if (b[510] == 0x55 && b[511] == 0xAA) strcpy(d->parts, "in use (MBR)");
    } else strcpy(d->parts, "unreadable");
    page_free(b, 16384 + 8192);
}
static void scan(void) {
    EFI_GUID g = G_BLK; EFI_HANDLE *h; u64 n = 0, i; EFI_LOADED *li = proto(IH, (EFI_GUID)G_LOADED); EFI_DP *me = proto(li->Device, (EFI_GUID)G_DP); int ml = me ? dp_len(me) : 0;
    nd = 0;
    if (EFI_ERR(BS->LocateHandleBuffer(2, &g, 0, &n, &h))) return;
    for (i = 0; i < n && nd < 32; i++) {
        EFI_BLK *b = proto(h[i], g); Disk *d = &dk[nd]; int l;
        if (!b || !b->Media->Present || b->Media->LogicalPartition || b->Media->ReadOnly || b->Media->BlockSize > 4096 || !b->Media->LastBlock) continue;
        memset(d, 0, sizeof *d); d->h = h[i]; d->b = b; d->bytes = (b->Media->LastBlock + 1) * b->Media->BlockSize;
        if (!(d->dp = proto(h[i], (EFI_GUID)G_DP))) continue;
        l = dp_len(d->dp); d->self = me && ml >= l && !memcmp(me, d->dp, l);
        describe(d); nd++;
    }
    BS->FreePool(h);
}
/* ---- the number of a disk, everywhere the same: "disks", "disk", "drives", FILES. In the order of the firmware, as scan() has them; what is on them is only looked at once ---- */
static Disk all_[32]; static int nall; static void all_now(void) {
    static u64 at; static int any; EFI_GUID g = G_BLK; EFI_HANDLE *h; u64 n = 0, i; Disk was[32]; int nwas = nall, k, c = 0; if (any && ticks_ms() - at < 2000) return; any = 1; at = ticks_ms(); if (EFI_ERR(BS->LocateHandleBuffer(2, &g, 0, &n, &h))) return; memcpy(was, all_, sizeof was);
    for (i = 0; i < n && c < 32; i++) { EFI_BLK *b = proto(h[i], g); EFI_DP *p; if (!b || !b->Media->Present || b->Media->LogicalPartition || b->Media->ReadOnly || b->Media->BlockSize > 4096 || !b->Media->LastBlock || !(p = proto(h[i], (EFI_GUID)G_DP))) continue; for (k = 0; k < nwas && !(was[k].h == h[i] && was[k].b == b && was[k].bytes == (b->Media->LastBlock + 1) * b->Media->BlockSize); k++); if (k < nwas) { all_[c++] = was[k]; continue; } memset(&all_[c], 0, sizeof *all_); all_[c].h = h[i]; all_[c].b = b; all_[c].dp = p; all_[c].bytes = (b->Media->LastBlock + 1) * b->Media->BlockSize; describe(&all_[c++]); }
    nall = c; BS->FreePool(h);
}
/* of the disk that dev is, or that it is a part of. 0: none of them */
int disk_number(EFI_HANDLE dev) { EFI_DP *p = dev ? proto(dev, (EFI_GUID)G_DP) : 0; int i, l, n = p ? dp_len(p) : 0; all_now(); for (i = 0; p && i < nall; i++) if ((l = dp_len(all_[i].dp)) <= n && !memcmp(p, all_[i].dp, l)) return i + 1; return 0; }
int disk_number_of(EFI_BLK *b) { int i; all_now(); for (i = 0; i < nall; i++) if (all_[i].b == b) return i + 1; return 0; }
int disk_about(int nr, char *model, char *bus, char *has, u64 *bytes) { all_now(); if (nr < 1 || nr > nall) return 0; strcpy(model, all_[nr - 1].model); strcpy(bus, all_[nr - 1].bus); strcpy(has, all_[nr - 1].parts); *bytes = all_[nr - 1].bytes; return 1; }
void cmd_disks(void) {
    int i; scan();
    printf(T_SUB "  %-3s %-5s %-34s %12s  %s" T_TEXT "\n", "NR", "BUS", "MODEL", "SIZE", "CONTENTS");
    for (i = 0; i < nd; i++) printf("  %s%-3d" T_TEXT " %-5s %-34.34s %7u.%u GB  %s%s" T_TEXT "\n", T_HI, i + 1, dk[i].bus, dk[i].model, (u32)(dk[i].bytes / 1000000000), (u32)(dk[i].bytes / 100000000 % 10), dk[i].parts, dk[i].self ? T_PC "  <- running from this" : "");
    if (!nd) printf("  no disks found\n");
}

static int wr(Disk *d, u64 lba, u64 blocks, void *b) { return !EFI_ERR(d->b->Write(d->b, d->b->Media->MediaId, lba, blocks * d->b->Media->BlockSize, b)); }
static int zero(Disk *d, u64 lba, u64 blocks) { u64 chunk = (1 << 20) / d->b->Media->BlockSize; u8 *z = page_alloc(1 << 20); int ok = 1; memset(z, 0, 1 << 20); while (blocks && ok) { u64 n = blocks < chunk ? blocks : chunk; ok = wr(d, lba, n, z); lba += n; blocks -= n; } page_free(z, 1 << 20); return ok; }
static void mkguid(u8 *g) { u64 x = rdtsc_(); Clock c = now(); int i; x ^= (u64)c.sec << 40 ^ (u64)c.min << 48; for (i = 0; i < 16; i++) { x ^= x << 13; x ^= x >> 7; x ^= x << 17; g[i] = (u8)(x >> 24); } g[7] = g[7] & 15 | 0x40; g[8] = g[8] & 63 | 0x80; }

static int mkgpt(Disk *d, u64 first, u64 last, u8 *partguid) {
    static const u8 esp[16] = { 0x28,0x73,0x2A,0xC1,0x1F,0xF8,0xD2,0x11,0xBA,0x4B,0x00,0xA0,0xC9,0x3E,0xC9,0x3B };
    u32 bs = d->b->Media->BlockSize, eb = 16384 / bs; u64 end = d->b->Media->LastBlock; u8 *m = page_alloc(4096), *h = page_alloc(4096), *e = page_alloc(16384), dg[16]; int i, ok; const char *nm = OS_NAME;
    memset(m, 0, 4096); memset(e, 0, 16384);
    m[446 + 2] = 2; m[446 + 4] = 0xEE; m[446 + 5] = m[446 + 6] = m[446 + 7] = 0xFF; *(u32 *)(m + 454) = 1; *(u32 *)(m + 458) = end > 0xffffffffULL ? 0xffffffff : (u32)end; m[510] = 0x55; m[511] = 0xAA;
    mkguid(dg); mkguid(partguid);
    memcpy(e, esp, 16); memcpy(e + 16, partguid, 16); *(u64 *)(e + 32) = first; *(u64 *)(e + 40) = last; for (i = 0; nm[i]; i++) e[56 + i * 2] = nm[i];
    for (i = 0, ok = 1; i < 2 && ok; i++) {
        u64 me = i ? 1 : end, other = i ? end : 1, tab = i ? 2 : end - eb;      /* backup first, primary last */
        memset(h, 0, 4096); memcpy(h, "EFI PART", 8); *(u32 *)(h + 8) = 0x10000; *(u32 *)(h + 12) = 92; *(u64 *)(h + 24) = me; *(u64 *)(h + 32) = other; *(u64 *)(h + 40) = 2 + eb; *(u64 *)(h + 48) = end - eb - 1;
        memcpy(h + 56, dg, 16); *(u64 *)(h + 72) = tab; *(u32 *)(h + 80) = 128; *(u32 *)(h + 84) = 128; *(u32 *)(h + 88) = crc32(0, e, 16384); *(u32 *)(h + 16) = crc32(0, h, 92);
        ok = wr(d, tab, eb, e) && wr(d, me, 1, h);
    }
    ok = ok && wr(d, 0, 1, m);
    page_free(m, 4096); page_free(h, 4096); page_free(e, 16384); return ok;
}
static int mkfat(Disk *d, u64 start, u64 tot) {
    u32 bs = d->b->Media->BlockSize, spc, fat = 1, clus, need; u64 bytes = tot * bs; u8 *b = page_alloc(4096), *f = page_alloc(4096); int ok;
    spc = (bytes < (u64)300 << 20 ? 512 : bytes <= (u64)8 << 30 ? 4096 : bytes <= (u64)16 << 30 ? 8192 : 16384) / bs; if (!spc) spc = 1;
    for (;;) { clus = (u32)((tot - 32 - 2 * (u64)fat) / spc); need = (u32)(((u64)(clus + 2) * 4 + bs - 1) / bs); if (need <= fat) break; fat = need; }
    memset(b, 0, 4096); memcpy(b, "\xEB\x58\x90SILDENOS", 11); *(u16 *)(b + 11) = bs; b[13] = spc; *(u16 *)(b + 14) = 32; b[16] = 2; b[21] = 0xF8; *(u16 *)(b + 24) = 63; *(u16 *)(b + 26) = 255; *(u32 *)(b + 28) = (u32)start; *(u32 *)(b + 32) = (u32)tot; *(u32 *)(b + 36) = fat; *(u32 *)(b + 44) = 2; *(u16 *)(b + 48) = 1; *(u16 *)(b + 50) = 6; b[64] = 0x80; b[66] = 0x29; *(u32 *)(b + 67) = (u32)rdtsc_(); memcpy(b + 71, "SILDENOS   FAT32   ", 19); b[510] = 0x55; b[511] = 0xAA;
    memset(f, 0, 4096); *(u32 *)f = 0x41615252; *(u32 *)(f + 484) = 0x61417272; *(u32 *)(f + 488) = clus - 1; *(u32 *)(f + 492) = 3; f[510] = 0x55; f[511] = 0xAA;
    ok = zero(d, start, 32 + 2 * (u64)fat + spc);
    ok = ok && wr(d, start + 1, 1, f) && wr(d, start + 7, 1, f) && wr(d, start + 6, 1, b);
    memset(f, 0, 4096); *(u32 *)f = 0x0FFFFFF8; *(u32 *)(f + 4) = 0x0FFFFFFF; *(u32 *)(f + 8) = 0x0FFFFFFF;
    ok = ok && wr(d, start + 32, 1, f) && wr(d, start + 32 + fat, 1, f);
    memset(f, 0, 4096); memcpy(f, "SILDENOS   ", 11); f[11] = 8;                                                      /* volume label */
    ok = ok && wr(d, start + 32 + 2 * (u64)fat, 1, f) && wr(d, start, 1, b);
    d->b->Flush(d->b); page_free(b, 4096); page_free(f, 4096); return ok;
}
static EFI_HANDLE find_part(const u8 *guid, EFI_DP **hd) {
    EFI_GUID g = G_SFS; EFI_HANDLE *h, r = 0; u64 n = 0, i; EFI_DP *p;
    if (EFI_ERR(BS->LocateHandleBuffer(2, &g, 0, &n, &h))) return 0;
    for (i = 0; i < n && !r; i++) for (p = proto(h[i], (EFI_GUID)G_DP); p && p->Type != 0x7f && p->Len >= 4; p = (EFI_DP *)((u8 *)p + p->Len)) if (p->Type == 4 && p->SubType == 1 && !memcmp((u8 *)p + 24, guid, 16)) { r = h[i]; *hd = p; }
    BS->FreePool(h); return r;
}
/* add "sildenOS" to the firmware boot list, first in order */
static int boot_entry(EFI_DP *hd) {
    EFI_GUID g = G_GLOBAL; u16 name[9], order[128], *d; u8 o[512], old[1024]; u64 n; int i, k = 0, slot = -1, cnt = 0; const char *s; const char *file = "\\EFI\\BOOT\\BOOTX64.EFI"; int fl = (strlen(file) + 1) * 2;
#define VN(x) { const char *q = "Boot"; int z; for (z = 0; z < 4; z++) name[z] = q[z], name[4 + z] = "0123456789ABCDEF"[(x) >> (12 - 4 * z) & 15]; name[8] = 0; }
    for (i = 0; i < 0x80; i++) { int same = 1; VN(i); n = sizeof old; if (EFI_ERR(ST->RT->GetVariable(name, &g, 0, &n, old))) { if (slot < 0) slot = i; continue; } for (s = OS_NAME, d = (u16 *)(old + 6); *s; s++, d++) if ((*d | 32) != (*s | 32)) { same = 0; break; } if (same && !*d) { slot = i; break; } }
    if (slot < 0) return 0;
    *(u32 *)o = 1; *(u16 *)(o + 4) = hd->Len + 4 + fl + 4; k = 6; for (s = OS_NAME; ; s++) { *(u16 *)(o + k) = *s; k += 2; if (!*s) break; }
    memcpy(o + k, hd, hd->Len); k += hd->Len; o[k] = 4; o[k + 1] = 4; *(u16 *)(o + k + 2) = 4 + fl; k += 4; for (s = file; ; s++) { *(u16 *)(o + k) = *s; k += 2; if (!*s) break; } o[k] = 0x7f; o[k + 1] = 0xff; *(u16 *)(o + k + 2) = 4; k += 4;
    VN(slot); if (EFI_ERR(ST->RT->SetVariable(name, &g, 7, k, o))) return 0;
    { u16 bo[] = { 'B','o','o','t','O','r','d','e','r',0 }; n = sizeof order - 2; if (EFI_ERR(ST->RT->GetVariable(bo, &g, 0, &n, order + 1))) n = 0; order[0] = slot; for (i = 0; i < (int)(n / 2); i++) if (order[1 + i] != slot) order[1 + cnt++] = order[1 + i]; return !EFI_ERR(ST->RT->SetVariable(bo, &g, 7, (1 + cnt) * 2, order)); }
}

static int install_to(Disk *d) {
    int ok; char src[200]; u8 guid[16]; EFI_HANDLE p; EFI_DP *hd = 0; EFI_FILE *to, *keep; u64 bs, first, last, max; Snap s;
    (*nobreak)++; bs = d->b->Media->BlockSize; first = (1 << 20) / bs; last = d->b->Media->LastBlock - 16384 / bs - 1; max = ((u64)32 << 30) / bs; if (last - first + 1 > max) last = first + max - 1;
    last = (last + 1) / first * first - 1;                             /* end on a 1 MB boundary */
    printf("\n  1/5 formatting ...\n"); flush();
    BS->DisconnectController(d->h, 0, 0);                               /* let go of old partitions */
    ok = zero(d, 0, first) && mkfat(d, first, last - first + 1) && mkgpt(d, first, last, guid);
    d->b->Flush(d->b); BS->ConnectController(d->h, 0, 0, 1);
    if (!ok) { printf(T_BAD "Writing to the disk failed. Is it write-protected or worn out?" T_TEXT "\n"); (*nobreak)--; return 1; }
    p = find_part(guid, &hd); to = p ? open_root(p) : 0;
    if (!to) { printf(T_BAD "The firmware does not see the new partition yet." T_TEXT " Restart from the USB stick and run install once more.\n"); (*nobreak)--; return 1; }
    printf("  2/5 copying the boot manager ...\n"); flush();
    ok = copy_between(root, "/efi", to, "/efi", 0);
    printf("  3/5 copying the source and settings ...\n"); flush();
    snprintf(src, sizeof src, "/system/snap/%s/src", sys.snapshot);
    ok = ok && copy_out(src, to, "/src");
    /* from here on, the normal file functions work on the new disk */
    { size_t kn; char *k; char kp[200]; snprintf(kp, sizeof kp, "/system/snap/%s/kernel.efi", sys.snapshot); k = read_file(kp, &kn); keep = root;
      printf("  4/5 creating snapshot fresh ...\n"); flush();
      if (ok && k) { int w = sys.readonly, sm = sys.safemode; char sn[32]; strcpy(sn, sys.snapshot); root = to; sys.readonly = 0; sys.safemode = 0; sys.snapshot[0] = 0;
          ok = make_dir("/system/snap") && make_dir("/home"); if (ok && home_new(p)) printf("      /home gets the rest of the disk, with STDfs\n"); ok = ok && make_dir("/home/documents") && make_dir("/home/downloads") && write_file("/system/kernel.new", k, kn) && snap_create("fresh", "fresh install", "/system/kernel.new", 1) && snap_read("fresh", &s);
          if (ok) { strcpy(s.state, "good"); ok = snap_write(&s) && set_default("fresh"); settings_save(); } remove_path("/system/kernel.new");
          if (ok) copy_between(keep, "/system/firmware", to, "/system/firmware", 0);          /* Wi-Fi firmware */
          if (ok) copy_between(keep, "/system/fonts", to, "/system/fonts", 0); if (ok) medium_linux(keep, to); if (ok) ok = copy_between(keep, "/home/programs", home_root ? home_root : to, "/home/programs", 0);                /* letters for web pages */
          /* read the kernel back and compare */
          if (ok) { size_t m; char *q = read_file("/system/snap/fresh/kernel.efi", &m); ok = q && m == kn && !memcmp(q, k, m); free(q); }
          home_close(); root = keep; sys.readonly = w; sys.safemode = sm; strcpy(sys.snapshot, sn); }
      else ok = 0; free(k); }
    to->Close(to);
    if (!ok) { printf(T_BAD "Copying failed. The disk is not bootable." T_TEXT "\n"); (*nobreak)--; return 1; }
    printf("  5/5 adding sildenOS to the firmware boot menu ...\n"); flush();
    if (!boot_entry(hd)) printf(T_GW "  (the firmware refused; it will still find the disk by itself, or pick it in the boot menu)" T_TEXT "\n");
    d->b->Flush(d->b); (*nobreak)--;
    printf("\n" T_OK "Installed and verified." T_TEXT " Remove the USB stick and type " T_HI "reboot" T_TEXT ".\nAt the first start you choose your user name and password.\n");
    return 0;
}

static int fits(Disk *d) { if (d->self) { printf(T_BAD "sildenOS is running from that disk." T_TEXT "\n"); return 0; } if (d->bytes < (u64)256 << 20) { printf(T_BAD "That disk is too small (256 MB is the minimum)." T_TEXT "\n"); return 0; } return 1; }
int cmd_install(int argc, char **argv) {
    { void ask_settle(void); ask_settle(); }
    Disk *d; int i; char *a, want[40]; printf(T_HI "Install sildenOS on this machine" T_TEXT "\n\n"); cmd_disks(); if (!nd) return 1;
    printf("\n" T_BAD "The disk you choose is erased completely, including Windows, Linux and all files on it." T_TEXT "\n");
    a = read_line(T_HI "Disk number (empty = cancel): "); i = atoi(a); if (i < 1 || i > nd) { printf("Cancelled. Nothing was changed.\n"); return 1; } d = &dk[i - 1]; if (!fits(d)) return 1;
    printf("\n  %s  %s  %u GB  (%s)\n", d->bus, d->model, (u32)(d->bytes / 1000000000), d->parts); snprintf(want, 40, "ERASE %d", i);
    printf("To erase it and install, type " T_HI "%s" T_TEXT "\n", want); a = read_line(T_HI "> "); if (strcmp(a, want)) { printf("Cancelled. Nothing was changed.\n"); return 1; } return install_to(d);
}

/* ---- for the menu of the installer (setup.c) ---- */
int disks_count(void) { scan(); return nd; }
/* what stands in the menu about disk i; 0: it cannot be used */
int disk_line(int i, char *o, int n, char *more, int m) { Disk *d = &dk[i]; if (i < 0 || i >= nd) return 0; snprintf(o, n, "%-5s %-28.28s %5u GB", d->bus, d->model, (u32)(d->bytes / 1000000000)); snprintf(more, m, d->self ? "The installer has started from this one" : d->bytes < (u64)256 << 20 ? "Too small" : "Now on it: %s", d->parts); return !d->self && d->bytes >= (u64)256 << 20; }
int disk_install(int i) { return i >= 0 && i < nd && fits(&dk[i]) ? install_to(&dk[i]) : 1; }
/* the first disk with a sildenOS that is not this one. Its root is open afterwards; def: what it starts */
static EFI_FILE *installed(EFI_HANDLE *dev, char *def) {
    EFI_GUID g = G_SFS; EFI_HANDLE *h; u64 n = 0; int i, w = sys.readonly; EFI_LOADED *li = proto(IH, (EFI_GUID)G_LOADED); EFI_FILE *to = 0, *from = root; Snap *l;
    if (EFI_ERR(BS->LocateHandleBuffer(2, &g, 0, &n, &h))) return 0;
    for (i = 0; i < (int)n && !to; i++) { EFI_BLK *b = proto(h[i], (EFI_GUID)G_BLK); if (h[i] == li->Device || (b && b->Media->ReadOnly) || !(root = open_root(h[i]))) continue; if (exists("/system/installer") != 1 && snap_default(def) && snap_list(&l) > 0) { free(l); to = root; *dev = h[i]; } else root->Close(root); }
    root = from; sys.readonly = w; BS->FreePool(h); return to;
}
int installed_line(char *o, int n) { char def[32], u[40] = ""; EFI_HANDLE h; EFI_FILE *to = installed(&h, def), *from = root; char *t; Snap s; if (!to) return 0; root = to; if ((t = read_file("/system/user.cfg", 0))) cfg_get(t, "name", u, sizeof u); free(t); if (!snap_read(def, &s)) s.note[0] = 0; root = from; to->Close(to); snprintf(o, n, "%s%s%s%s%.60s", u[0] ? "Installed for " : "Installed", u, ", starting with snapshot ", def, s.note[0] ? "" : ""); if (s.note[0]) snprintf(o + strlen(o), n - strlen(o), " (%.60s)", s.note); return u[0] ? 2 : 1; }
/* the way it starts: the boot manager from here, the firmware's list, and which snapshot. Nothing else is touched */
int cmd_repair(int argc, char **argv) {
    char def[32], *b, *q, *a; EFI_HANDLE h; EFI_FILE *to = installed(&h, def), *from = root; int w = sys.readonly, ok, i, n; size_t bn, m; Snap *l; EFI_DP *p; if (!to) { printf("No installed sildenOS was found.\n"); return 1; }
    b = read_file("/efi/boot/bootx64.efi", &bn); (*nobreak)++; root = to; sys.readonly = 0; printf("  the boot manager ...\n"); ok = b && make_dir("/efi") && make_dir("/efi/boot") && write_file("/efi/boot/bootx64.efi", b, bn) && (q = read_file("/efi/boot/bootx64.efi", &m)) && m == bn && !memcmp(q, b, bn); free(b); (*nobreak)--;
    if (!ok) printf(T_BAD "It could not be written." T_TEXT "\n"); printf("  the firmware's list ...\n"); for (p = proto(h, (EFI_GUID)G_DP); p && p->Type != 0x7f && p->Len >= 4 && !(p->Type == 4 && p->SubType == 1); p = (EFI_DP *)((u8 *)p + p->Len)); if (!p || p->Type != 4 || !boot_entry(p)) printf(T_GW "  the firmware refused; it can still find the disk by itself" T_TEXT "\n");
    n = snap_list(&l); printf("\nIts snapshots:\n"); for (i = 0; i < n; i++) printf("  " T_HI "%2d" T_TEXT "  %-12s %-17s %s%s\n", i + 1, l[i].name, l[i].date, l[i].note, strcmp(l[i].name, def) ? "" : T_OK "  starts now" T_TEXT);
    a = read_line(T_HI "Which one should start (empty = as it is)? "); i = atoi(a); if (i > 0 && i <= n) { strcpy(l[i - 1].state, "good"); ok = snap_write(&l[i - 1]) && set_default(l[i - 1].name) && ok; printf("From now on it starts " T_HI "%s" T_TEXT ".\n", l[i - 1].name); } free(l);
    root = from; sys.readonly = w; to->Close(to); printf(ok ? T_OK "Done." T_TEXT "\n" : T_BAD "Not everything worked." T_TEXT "\n"); return !ok;
}

/* From the USB stick, for whoever does not remember the password of the installed sildenOS. The disk is not encrypted, so this gives nothing away */
int cmd_forgot(int argc, char **argv) {
    EFI_GUID g = G_SFS; EFI_HANDLE *h; u64 n = 0; int i, done = 0, w = sys.readonly; EFI_LOADED *li = proto(IH, (EFI_GUID)G_LOADED); EFI_FILE *from = root, *to; char *t, name[40], *a;
    if (!sys.installer) { printf("Start from the sildenOS USB stick and type " T_HI "forgot" T_TEXT " there. (user password changes a password you know.)\n"); return 1; }
    if (!EFI_ERR(BS->LocateHandleBuffer(2, &g, 0, &n, &h))) for (i = 0; i < (int)n && !done; i++) {
        EFI_BLK *b = proto(h[i], (EFI_GUID)G_BLK); if (h[i] == li->Device || (b && b->Media->ReadOnly) || !(to = open_root(h[i]))) continue;
        root = to; t = read_file("/system/user.cfg", 0); root = from;
        if (t && cfg_get(t, "name", name, 40)) { printf("The installed sildenOS belongs to " T_HI "%s" T_TEXT ". Its files stay; the next start asks for a new name and password.\n", name); a = read_line(T_HI "Remove the old password? (y/n) "); done = 1; if (*a == 'y' || *a == 'Y') { root = to; sys.readonly = 0; if (remove_path("/system/user.cfg")) done = 2; root = from; sys.readonly = w; } }
        free(t); to->Close(to);
    }
    printf(done == 2 ? T_OK "Done." T_TEXT " Remove the USB stick and type " T_HI "reboot" T_TEXT ".\n" : done ? "Nothing was changed.\n" : "No installed sildenOS with a password was found.\n"); return done != 2;
}

/* From the USB stick: give an installed sildenOS this version as its next snapshot. Files, settings, aliases and old snapshots stay. */
int cmd_upgrade(int argc, char **argv) {
    { void ask_settle(void); ask_settle(); }
    EFI_GUID g = G_SFS; EFI_HANDLE *h; u64 n = 0; int i, max = 0, cnt, ok = 0, w = sys.readonly, sm = sys.safemode; EFI_LOADED *li = proto(IH, (EFI_GUID)G_LOADED); EFI_FILE *to = 0, *from = root; Snap *l; char me[32], def[32], src[200], name[32], *k, *a; size_t kn;
    strcpy(me, sys.snapshot); snprintf(src, sizeof src, "/system/snap/%s/kernel.efi", me);
    if (!(k = read_file(src, &kn))) { printf(T_BAD "cannot read %s" T_TEXT "\n", src); return 1; }
    if (!EFI_ERR(BS->LocateHandleBuffer(2, &g, 0, &n, &h))) for (i = 0; i < (int)n && !to; i++) {
        EFI_BLK *b = proto(h[i], (EFI_GUID)G_BLK); if (h[i] == li->Device || (b && b->Media->ReadOnly)) continue;
        if ((root = open_root(h[i]))) { sys.readonly = 0; if (snap_default(def) && snap_list(&l) > 0) { to = root; if (home_open(h[i]) < 0) printf(T_GW "/home of that disk could not be opened; its files are left alone." T_TEXT "\n"); } else root->Close(root); }
    }
    root = from; sys.readonly = w;
    if (!to) { printf("No installed sildenOS found on another disk. Use " T_HI "install" T_TEXT " for a new installation, or " T_HI "update" T_TEXT " in an installed sildenOS to get the newest version from the internet.\n"); free(k); return 1; }
    root = to; cnt = snap_list(&l); printf("Found an installed sildenOS with %d snapshot%s; it starts " T_HI "%s" T_TEXT " now.\n", cnt, cnt == 1 ? "" : "s", def);
    for (i = 0; i < cnt; i++) if (!strncmp(l[i].name, "update", 6) && atoi(l[i].name + 6) > max) max = atoi(l[i].name + 6); root = from; snprintf(name, sizeof name, "update%d", max + 1);
    printf("Version %s becomes " T_HI "%s" T_TEXT ". Your files, settings and snapshots stay. The old source is copied to /home/before-upgrade.\n", OS_VERSION, name);
    a = read_line(T_HI "Continue? (y/n) "); if (*a != 'y' && *a != 'Y') { home_close(); printf("Cancelled. Nothing was changed.\n"); free(k); return 1; }
    snprintf(src, sizeof src, "/system/snap/%s/src", me); if (exists(src) != 2) { home_close(); printf(T_BAD "The source of this sildenOS is not on the disk it started from." T_TEXT " Start from the USB stick for this. Nothing was changed.\n"); free(k); return 1; }
    (*nobreak)++;
    root = to; sys.readonly = 0; sys.safemode = 0; strcpy(sys.snapshot, def); printf("  copying ...\n"); flush();
    make_dir("/home/documents"); make_dir("/home/downloads"); remove_path("/home/before-upgrade");
    ok = (exists("/src") != 2 || (copy_tree("/src", "/home/before-upgrade", 1) && remove_path("/src"))) && copy_here(from, src, "/src") && write_file("/system/kernel.new", k, kn) && snap_create(name, "upgrade to " OS_VERSION, "/system/kernel.new", 0) && set_default(name);
    if (ok) copy_between(from, "/system/firmware", to, "/system/firmware", 0); if (ok) copy_between(from, "/system/fonts", to, "/system/fonts", 0); if (ok) { int had = exists("/system/linux/system.img") == 1; if (medium_linux(from, to) && !had) remove_path("/system/browser.cfg"); }          /* it may say "sildenWEB" only because there was no Linux */
    if (ok) { Entry *e; int pn, z; char p[300], q[300]; root = from; pn = list_dir("/home/programs", &e); root = to; if (exists("/home/programs/built-in") == 2) { make_dir("/home/before-upgrade/programs"); copy_path("/home/programs/built-in", "/home/before-upgrade/programs/built-in"); } for (z = 0; z < pn; z++) if (e[z].dir) { static const char *const part[] = { "main.wren", "Modules" }; int y; for (y = 0; y < 2; y++) { snprintf(p, 300, "/home/programs/%s/%s", e[z].name, part[y]); if (!exists(p)) continue; make_dir("/home/before-upgrade/programs"); snprintf(q, 300, "/home/before-upgrade/programs/%s", e[z].name); make_dir(q); snprintf(q, 300, "/home/before-upgrade/programs/%s/%s", e[z].name, part[y]); copy_path(p, q); } } if (pn >= 0) free(e); copy_between(from, "/home/programs", home_root ? home_root : to, "/home/programs", 0); }      /* what the programs have saved (Data) stays */
    if (ok && (exists("/system/claude.cfg") || exists("/system/claude.ses"))) { remove_path("/system/claude.cfg"); remove_path("/system/claude.ses"); printf("  the API key and the conversation that version 1.8 kept were removed\n"); }
    if (ok) {                                                        /* the boot manager as well: the old one is kept beside it, and comes back if the new one cannot be read back */
        size_t bn, on, m; char *b, *o, *q; root = from; b = read_file("/efi/boot/bootx64.efi", &bn); root = to; o = read_file("/efi/boot/bootx64.efi", &on);
        if (b && o && (bn != on || memcmp(b, o, bn)) && write_file("/efi/boot/bootx64.old", o, on)) { int good = write_file("/efi/boot/bootx64.efi", b, bn); q = read_file("/efi/boot/bootx64.efi", &m); if (!good || !q || m != bn || memcmp(q, b, bn)) write_file("/efi/boot/bootx64.efi", o, on); free(q); }
        free(b); free(o);
    }
    remove_path("/system/kernel.new"); home_close(); root = from; sys.readonly = w; sys.safemode = sm; strcpy(sys.snapshot, me); to->Close(to); free(k); (*nobreak)--;
    if (!ok) { printf(T_BAD "The upgrade failed (disk full?). The installed system still starts %s." T_TEXT "\n", def); return 1; }
    printf(T_OK "Done." T_TEXT " Remove the USB stick and type " T_HI "reboot" T_TEXT ". If %s does not start, the machine returns to %s by itself.\n", name, def); return 0;
}
