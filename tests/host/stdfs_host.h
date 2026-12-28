/* what src/kernel/stdfs.c needs from the kernel, for tests/host/stdfs_test.c */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <time.h>
#include <sys/mman.h>
typedef unsigned char u8; typedef unsigned short u16; typedef unsigned u32; typedef unsigned long long u64; typedef short i16; typedef long long i64; typedef u64 EFI_STATUS;
typedef struct { u32 a; u16 b, c; u8 d[8]; } EFI_GUID;
typedef struct { u16 Year; u8 Month, Day, Hour, Minute, Second, Pad1; u32 Nano; i16 Zone; u8 Dst, Pad2; } EFI_TIME;
typedef struct { u64 Size, FileSize, PhysicalSize; EFI_TIME Create, Access, Modify; u64 Attr; u16 Name[1]; } EFI_FILE_INFO;
typedef struct { u64 Size; u8 ReadOnly; u8 pad[7]; u64 VolSize, FreeSpace; u32 BlockSize; u16 Label[1]; } EFI_FS_INFO;
typedef struct EFI_FILE { u64 Rev; EFI_STATUS (*Open)(void *, struct EFI_FILE **, u16 *, u64 mode, u64 attr); EFI_STATUS (*Close)(void *); EFI_STATUS (*Delete)(void *); EFI_STATUS (*Read)(void *, u64 *, void *); EFI_STATUS (*Write)(void *, u64 *, void *); EFI_STATUS (*GetPosition)(void *, u64 *); EFI_STATUS (*SetPosition)(void *, u64); EFI_STATUS (*GetInfo)(void *, EFI_GUID *, u64 *, void *); EFI_STATUS (*SetInfo)(void *, EFI_GUID *, u64, void *); EFI_STATUS (*Flush)(void *); } EFI_FILE;
typedef struct { u32 MediaId; u8 Removable, Present, LogicalPartition, ReadOnly, WriteCaching; u32 BlockSize, IoAlign; u64 LastBlock; } BLK_MEDIA;
typedef struct { u64 Rev; BLK_MEDIA *Media; void *Reset; EFI_STATUS (*Read)(void *, u32, u64 lba, u64 bytes, void *); EFI_STATUS (*Write)(void *, u32, u64 lba, u64 bytes, void *); EFI_STATUS (*Flush)(void *); } EFI_BLK;
#define EFI_ERR(x) ((x) >> 63)
#define G_FINFO   {0x09576e92,0x6d3f,0x11d2,{0x8e,0x39,0x00,0xa0,0xc9,0x69,0x72,0x3b}}
#define G_FSINFO  {0x09576e93,0x6d3f,0x11d2,{0x8e,0x39,0x00,0xa0,0xc9,0x69,0x72,0x3b}}
typedef struct { int year, month, day, hour, min, sec; } Clock;
static Clock now(void) { Clock c = { 2026, 12, 28, 1, 2, 3 }; return c; }
static u64 clock_; static u64 ticks_ms(void) { return clock_; }
static void *page_alloc(size_t n) { void *p = 0; return posix_memalign(&p, 4096, n) ? 0 : p; }
static void page_free(void *p, size_t n) { (void)n; free(p); }
static int loud; static void klog(const char *f, ...) { va_list a; if (!loud) return; va_start(a, f); vprintf(f, a); va_end(a); }
static void committed(u64 gen);
