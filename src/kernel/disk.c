/* Memory that the firmware's disk driver cannot use. A disk reads and writes memory by itself (DMA), and the firmware has to make the place it is given reachable for it. On a PC with
 * much memory a firmware may refuse that for some of it (what the log of a real one showed: "not supported", at once, all for places above 32 GB, while other reads went well). Which part of the memory
 * something gets is chance, so files could suddenly not be read or written, although the disk is well.
 * So sildenOS puts itself between everybody, the firmware's own file system too, and the functions of each disk that is built in: what was refused is done once more through memory below
 * 4 GB, which every driver can use. A read or write that is repeated does no harm: it is the same blocks with the same content. */
#include "kernel.h"
enum { MOST = 48, LOW = 1 << 20 };
typedef EFI_STATUS (*Rw)(void *, u32, u64, u64, void *);
static struct { EFI_BLK *b; Rw r, w; } dk[MOST]; static int ndk, said; static u8 *low[2]; static int busy[2]; static int test;      /* low: 0 for blocks, 1 for files; a file may need blocks meanwhile */
static int worth(EFI_STATUS s) { int c = (int)(s & 255); return EFI_ERR(s) && c != 2 && c != 4 && c != 8 && c != 11 && c != 12 && c != 13; }      /* not: a wrong question, read-only, full, no disk, another disk */
static int high(void *p, u64 n) { int k; for (k = 0; k < 2; k++) if (low[k] && (u8 *)p >= low[k] && (u8 *)p + n <= low[k] + LOW) return 0; return 1; }      /* anything but our own */
static void tell(const char *what, EFI_STATUS s, void *p, u64 n, EFI_STATUS then) { if (said < 12) { said++; klog("disk: %s of %d KB, memory at %llx: the firmware refuses (%d); through memory below 4 GB: %s (%d)\n", what, (int)(n >> 10), (u64)p, (int)(s & 255), EFI_ERR(then) ? "refused too" : "done", (int)(then & 255)); } }
static EFI_STATUS one(Rw f, EFI_BLK *b, u32 id, u64 lba, u64 n, void *p) { return test && high(p, n) ? 1ull << 63 | 3 : f(b, id, lba, n, p); }
static EFI_STATUS both(void *me, u32 id, u64 lba, u64 n, void *p, int wr) {
    EFI_BLK *b = me; int ssd_io(EFI_BLK *b, int wr, u64 lba, u64 n, void *p); Rw f; EFI_STATUS s, r = 0; u64 at = 0; u32 bs = b->Media->BlockSize; int i; for (i = 0; i < ndk && dk[i].b != b; i++); if (i == ndk) return 1ull << 63 | 7; f = wr ? dk[i].w : dk[i].r; if (n && id == b->Media->MediaId && ssd_io(b, wr, lba, n, p)) return 0;      /* straight to an NVMe drive (nvme.c), if that works here */
    s = one(f, b, id, lba, n, p); if (!worth(s) || !high(p, n) || !low[0] || busy[0] || test == 2) return s; busy[0] = 1;
    while (at < n && !EFI_ERR(r)) { u64 k = n - at > LOW ? LOW : n - at; if (wr) memcpy(low[0], (u8 *)p + at, k); r = f(b, id, lba + at / bs, k, low[0]); if (!wr && !EFI_ERR(r)) memcpy((u8 *)p + at, low[0], k); at += k; }
    busy[0] = 0; tell(wr ? "writing" : "reading", s, p, n, r); return r;
}
static EFI_STATUS d_read(void *me, u32 id, u64 lba, u64 n, void *p) { return both(me, id, lba, n, p, 0); }
static EFI_STATUS d_write(void *me, u32 id, u64 lba, u64 n, void *p) { return both(me, id, lba, n, p, 1); }
/* before the first file is read. Only what is built in: the firmware forgets a stick that is pulled out */
void disk_init(void) {
    EFI_GUID g = G_BLK; EFI_HANDLE *h; u64 n = 0, i; int k;
    for (k = 0; k < 2; k++) { u64 a = 0xFFFFFFFF; if (!EFI_ERR(BS->AllocatePages(1, 2, LOW / 4096, &a))) low[k] = (u8 *)a; } if (!low[0]) klog("disk: no memory below 4 GB\n");
    if (EFI_ERR(BS->LocateHandleBuffer(2, &g, 0, &n, &h))) return;
    for (i = 0; i < n && ndk < MOST; i++) { EFI_BLK *b = proto(h[i], g); for (k = 0; b && k < ndk; k++) if (dk[k].b == b) b = 0; if (!b || !b->Media || b->Media->Removable || !b->Media->Present || !b->Read || !b->Write) continue; dk[ndk].b = b; dk[ndk].r = b->Read; dk[ndk++].w = b->Write; b->Read = d_read; b->Write = d_write; }
    BS->FreePool(h);
}
/* only for tests/vm/highmem.py: the firmware refuses all memory but low[] ("rescue"), and nothing is done about it ("refuse") */
void disk_test(void) { char *t = read_file("/system/disk.test", 0); if (t) test = !strncmp(t, "refuse", 6) ? 2 : !strncmp(t, "rescue", 6); free(t); if (test) klog("disk: a test: all other memory is refused%s\n", test == 2 ? ", without help" : ""); }
/* Read and Write of a file, for a firmware whose file system does not come through here */
EFI_STATUS file_rw(EFI_FILE *f, u64 *n, void *p, int wr) {
    u64 want = *n, at = 0, pos = 0; int know = low[1] && !busy[1] && high(p, want) && test != 2 && !EFI_ERR(f->GetPosition(f, &pos)); EFI_STATUS s = wr ? f->Write(f, n, p) : f->Read(f, n, p), r = 0;
    if (!worth(s) || !know || EFI_ERR(f->SetPosition(f, pos))) return s; busy[1] = 1;
    while (at < want && !EFI_ERR(r)) { u64 k = want - at > LOW ? LOW : want - at, l = k; if (wr) memcpy(low[1], (u8 *)p + at, k); r = wr ? f->Write(f, &l, low[1]) : f->Read(f, &l, low[1]); if (EFI_ERR(r)) break; if (!wr) memcpy((u8 *)p + at, low[1], l); at += l; if (l < k) break; }
    busy[1] = 0; *n = at; tell(wr ? "writing a file" : "reading a file", s, p, want, r); return r;
}
