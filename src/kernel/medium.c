/* Where the installer finds Linux and Firefox's programs. The ISO has SildenOS twice: complete in a partition, which a USB stick starts
 * from, and small (a disc can only start from an image below 32 MB, and Ventoy shows the ISO as a disc), without Linux. Started from
 * the small one, the complete one is on the same medium but the firmware does not show it. So it is shown to the firmware here: a
 * "disk" that is a window into the medium, on which the firmware's own FAT driver opens the files. Only reading. */
#include "kernel.h"
#define SYSTEM "/silden/linux/system.img"
static struct { EFI_BLK io; BLK_MEDIA media; EFI_BLK *under; u32 id; u64 first; EFI_HANDLE h; EFI_FILE *root; } W;
static EFI_STATUS w_read(void *me, u32 id, u64 lba, u64 bytes, void *buf) {
    u32 bs = W.media.BlockSize; if (!bytes) return 0; if (bytes % bs) return 0x8000000000000004ULL; if (lba > W.media.LastBlock || bytes / bs > W.media.LastBlock - lba + 1) return 0x8000000000000002ULL;
    return W.under->Read(W.under, W.under->Media->MediaId, W.first + lba, bytes, buf);
}
static EFI_STATUS w_write(void *me, u32 id, u64 lba, u64 bytes, void *buf) { return 0x8000000000000008ULL; }
static EFI_STATUS w_nothing(void *me) { return 0; }
static EFI_STATUS w_reset(void *me, u8 more) { return 0; }
static int has(EFI_FILE *r, const char *path) { EFI_FILE *keep = root; int k; root = r; k = exists(path); root = keep; return k == 1; }
/* does this medium carry our ISO? Then the window is put on its complete partition */
static int look(EFI_BLK *b) {
    u32 bs = b->Media->BlockSize; u8 *p; int i, ok = 0; u64 at = 0, end = 0, lba; if (!b->Media->Present || b->Media->LogicalPartition || (bs != 512 && bs != 2048) || (b->Media->LastBlock + 1) * bs < 1 << 20) return 0;
    if (!(p = page_alloc(65536))) return 0;
    if (!EFI_ERR(b->Read(b, b->Media->MediaId, 0, 65536, p)) && !memcmp(p + 32769, "CD001", 5) && !memcmp(p + 32808, "SILDENOS", 8) && !memcmp(p + 512, "EFI PART", 8)) {
        static const u8 esp[4] = { 0x28, 0x73, 0x2A, 0xC1 }; u32 sz = *(u32 *)(p + 512 + 84); lba = *(u64 *)(p + 512 + 72);                 /* the table counts in 512 bytes, also on a disc */
        if (sz >= 128 && sz <= 512 && lba * 512 + 16 * sz <= 65536) for (i = 0; i < 16 && !ok; i++) { u8 *e = p + lba * 512 + i * sz; if (memcmp(e, esp, 4)) continue; at = *(u64 *)(e + 32) * 512; end = (*(u64 *)(e + 40) + 1) * 512; ok = at % bs == 0 && end > at && end <= (b->Media->LastBlock + 1) * bs; }
    }
    page_free(p, 65536); if (!ok) return 0;
    W.under = b; W.first = at / bs; W.media = *b->Media; W.media.LogicalPartition = 1; W.media.ReadOnly = 1; W.media.WriteCaching = 0; W.media.LastBlock = (end - at) / bs - 1;
    W.io.Rev = 0x10000; W.io.Media = &W.media; W.io.Reset = (void *)w_reset; W.io.Read = w_read; W.io.Write = w_write; W.io.Flush = w_nothing; return 1;
}
void medium_close(void) { EFI_GUID g = G_BLK; if (W.root) W.root->Close(W.root); if (W.h) { BS->DisconnectController(W.h, 0, 0); if (EFI_ERR(BS->Uninstall(W.h, &g, &W.io))) return; } memset(&W, 0, sizeof W); }
/* the root of the complete system on the medium we started from, or 0 */
EFI_FILE *medium_open(void) {
    EFI_GUID gf = G_SFS, gb = G_BLK; EFI_HANDLE *h; u64 n = 0, i; EFI_FILE *r; if (has(root, SYSTEM)) return root; medium_close();
    if (!EFI_ERR(BS->LocateHandleBuffer(2, &gf, 0, &n, &h))) { for (i = 0; i < n; i++) if ((r = open_root(h[i]))) { if (has(r, "/silden/installer") && has(r, SYSTEM)) { W.root = r; klog("medium: the firmware shows the complete system\n"); break; } r->Close(r); } BS->FreePool(h); if (W.root) return W.root; }
    n = 0; if (EFI_ERR(BS->LocateHandleBuffer(2, &gb, 0, &n, &h))) return 0;
    for (i = 0; i < n && !W.root; i++) { EFI_BLK *b = proto(h[i], gb); if (!b || !look(b)) continue; if (EFI_ERR(BS->Install(&W.h, &gb, 0, &W.io))) { W.h = 0; continue; } BS->ConnectController(W.h, 0, 0, 1); if ((r = open_root(W.h))) { if (has(r, SYSTEM)) W.root = r; else r->Close(r); } klog("medium: disc with the complete system at block %d: %s\n", (int)W.first, W.root ? "open" : "the firmware does not open it"); if (!W.root) medium_close(); }
    BS->FreePool(h); return W.root;
}
static u64 size_of(EFI_FILE *r, const char *path) { EFI_FILE *keep = root, *f; u64 s = 0; root = r; if ((f = file_open(path, 0))) { if (EFI_ERR(f->SetPosition(f, ~(u64)0)) || EFI_ERR(f->GetPosition(f, &s))) s = 0; f->Close(f); } root = keep; return s; }
/* Linux from the medium to the disk "to"; both are open roots. Says what became of it. 1: it is there */
int medium_linux(EFI_FILE *from, EFI_FILE *to) {
    EFI_FILE *keep = root, *full; int ok = 0, i; static const char *const f[] = { SYSTEM, "/silden/linux/kernel" }; root = from; full = medium_open(); root = keep;
    if (full) { printf("  copying Linux for Firefox (%d MB) ...\n", (int)(size_of(full, SYSTEM) >> 20)); flush(); ok = copy_between(full, "/silden/linux", to, "/silden/linux", 0); for (i = 0; i < 2; i++) { u64 a = size_of(full, f[i]); if (!a || a != size_of(to, f[i])) ok = 0; } }
    if (!full) printf(T_BAD "  Linux for Firefox is not on this medium." T_TEXT " Everything else works; the WEB tab is SildenWeb. Write the ISO to a stick\n  with write-usb.sh, start from it and type " T_HI "upgrade" T_TEXT ".\n");
    else if (!ok) printf(T_BAD "  Linux for Firefox could not be copied: is the disk full, or the stick worn out?" T_TEXT " Everything else works.\n");
    root = from; medium_close(); root = keep; return ok;
}
