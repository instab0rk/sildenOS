/* Minimal UEFI definitions (only what SildenOS uses). */
#ifndef EFI_H
#define EFI_H
#include "libc.h"
typedef u64 EFI_STATUS; typedef void *EFI_HANDLE; typedef void *EFI_EVENT;
#define EFI_ERR(s) ((i64)(s) < 0)
#define EFI_NOT_READY 0x8000000000000006ULL
#define EFI_WRITE_PROTECTED 0x8000000000000008ULL
typedef struct { u32 a; u16 b, c; u8 d[8]; } EFI_GUID;
typedef struct { u64 sig; u32 rev, size, crc, res; } EFI_HDR;
typedef struct { u16 Year; u8 Month, Day, Hour, Minute, Second, Pad1; u32 Nano; i16 Zone; u8 Dst, Pad2; } EFI_TIME;
typedef struct { u8 Type, SubType; u16 Len; } EFI_DP;            /* device path node */

typedef struct { u16 ScanCode, UnicodeChar; } EFI_KEY;
typedef struct { EFI_KEY Key; u32 Shift; u8 Toggle; u8 pad[3]; } EFI_KEYEX;
typedef struct EFI_CONIN { EFI_STATUS (*Reset)(void *, u8); EFI_STATUS (*ReadKey)(void *, EFI_KEY *); EFI_EVENT WaitForKey; } EFI_CONIN;
typedef struct EFI_CONINEX {
    EFI_STATUS (*Reset)(void *, u8); EFI_STATUS (*ReadKeyEx)(void *, EFI_KEYEX *); EFI_EVENT WaitForKeyEx;
    EFI_STATUS (*SetState)(void *, u8 *);
    EFI_STATUS (*RegisterKeyNotify)(void *, EFI_KEYEX *, EFI_STATUS (*fn)(EFI_KEYEX *), void **h);
    EFI_STATUS (*UnregisterKeyNotify)(void *, void *);
} EFI_CONINEX;
typedef struct EFI_CONOUT {
    void *Reset; EFI_STATUS (*OutputString)(void *, u16 *); void *TestString, *QueryMode, *SetMode, *SetAttribute;
    EFI_STATUS (*ClearScreen)(void *); void *SetCursor; EFI_STATUS (*EnableCursor)(void *, u8);
} EFI_CONOUT;

typedef struct {
    EFI_HDR h;
    u64 (*RaiseTPL)(u64); void (*RestoreTPL)(u64);
    EFI_STATUS (*AllocatePages)(int type, int mem, u64 pages, u64 *addr); EFI_STATUS (*FreePages)(u64 addr, u64 pages);
    EFI_STATUS (*GetMemoryMap)(u64 *size, void *map, u64 *key, u64 *dsize, u32 *dver);
    EFI_STATUS (*AllocatePool)(int mem, u64 n, void **p); EFI_STATUS (*FreePool)(void *p);
    EFI_STATUS (*CreateEvent)(u32 type, u64 tpl, void (*fn)(EFI_EVENT, void *), void *ctx, EFI_EVENT *e);
    EFI_STATUS (*SetTimer)(EFI_EVENT, int type, u64 t100ns); EFI_STATUS (*WaitForEvent)(u64 n, EFI_EVENT *e, u64 *idx);
    void *SignalEvent; EFI_STATUS (*CloseEvent)(EFI_EVENT); EFI_STATUS (*CheckEvent)(EFI_EVENT);
    EFI_STATUS (*Install)(EFI_HANDLE *, EFI_GUID *, int, void *); void *Reinstall; EFI_STATUS (*Uninstall)(EFI_HANDLE, EFI_GUID *, void *);
    EFI_STATUS (*HandleProtocol)(EFI_HANDLE, EFI_GUID *, void **); void *res;
    void *RegisterProtocolNotify; void *LocateHandle; EFI_STATUS (*LocateDevicePath)(EFI_GUID *, EFI_DP **, EFI_HANDLE *); void *InstallConfigTable;
    EFI_STATUS (*LoadImage)(u8 policy, EFI_HANDLE parent, EFI_DP *path, void *buf, u64 size, EFI_HANDLE *img);
    EFI_STATUS (*StartImage)(EFI_HANDLE, u64 *exitsize, u16 **exitdata); EFI_STATUS (*Exit)(EFI_HANDLE, EFI_STATUS, u64, u16 *); EFI_STATUS (*UnloadImage)(EFI_HANDLE);
    void *ExitBootServices, *GetNextMonotonicCount; EFI_STATUS (*Stall)(u64 us); EFI_STATUS (*SetWatchdogTimer)(u64 sec, u64 code, u64 n, u16 *d);
    EFI_STATUS (*ConnectController)(EFI_HANDLE, EFI_HANDLE *, EFI_DP *, u8 recursive); EFI_STATUS (*DisconnectController)(EFI_HANDLE, EFI_HANDLE, EFI_HANDLE);
    EFI_STATUS (*OpenProtocol)(EFI_HANDLE, EFI_GUID *, void **, EFI_HANDLE agent, EFI_HANDLE ctl, u32 attr); void *CloseProtocol, *OpenProtocolInfo, *ProtocolsPerHandle;
    EFI_STATUS (*LocateHandleBuffer)(int type, EFI_GUID *, void *key, u64 *n, EFI_HANDLE **h);
    EFI_STATUS (*LocateProtocol)(EFI_GUID *, void *, void **);
} EFI_BS;
typedef struct {
    EFI_HDR h;
    EFI_STATUS (*GetTime)(EFI_TIME *, void *); void *SetTime, *GetWakeup, *SetWakeup, *SetVirtualMap, *ConvertPointer;
    EFI_STATUS (*GetVariable)(u16 *, EFI_GUID *, u32 *attr, u64 *size, void *data); void *GetNextVariableName;
    EFI_STATUS (*SetVariable)(u16 *, EFI_GUID *, u32 attr, u64 size, void *data); void *GetNextHighMono;
    void (*ResetSystem)(int type, EFI_STATUS, u64, void *);
} EFI_RT;
typedef struct {
    EFI_HDR h; u16 *Vendor; u32 VendorRev; EFI_HANDLE ConInH; EFI_CONIN *ConIn; EFI_HANDLE ConOutH; EFI_CONOUT *ConOut;
    EFI_HANDLE ErrH; void *Err; EFI_RT *RT; EFI_BS *BS; u64 nTables; void *Tables;
} EFI_ST;

typedef struct { u32 Version, HRes, VRes, PixelFormat; u32 Mask[4]; u32 PixelsPerScanLine; } GOP_INFO;
typedef struct GOP {
    EFI_STATUS (*QueryMode)(void *, u32, u64 *, GOP_INFO **); EFI_STATUS (*SetMode)(void *, u32);
    EFI_STATUS (*Blt)(void *, u32 *buf, int op, u64 sx, u64 sy, u64 dx, u64 dy, u64 w, u64 h, u64 delta);
    struct { u32 MaxMode, Mode; GOP_INFO *Info; u64 InfoSize, FbBase, FbSize; } *Mode;
} GOP;
typedef struct { u32 Size; u8 *Edid; } EFI_EDID;

typedef struct { u64 Size, FileSize, PhysicalSize; EFI_TIME Create, Access, Modify; u64 Attr; u16 Name[1]; } EFI_FILE_INFO;
typedef struct { u64 Size; u8 ReadOnly; u8 pad[7]; u64 VolSize, FreeSpace; u32 BlockSize; u16 Label[1]; } EFI_FS_INFO;
typedef struct EFI_FILE {
    u64 Rev; EFI_STATUS (*Open)(void *, struct EFI_FILE **, u16 *, u64 mode, u64 attr); EFI_STATUS (*Close)(void *); EFI_STATUS (*Delete)(void *);
    EFI_STATUS (*Read)(void *, u64 *, void *); EFI_STATUS (*Write)(void *, u64 *, void *); EFI_STATUS (*GetPosition)(void *, u64 *); EFI_STATUS (*SetPosition)(void *, u64);
    EFI_STATUS (*GetInfo)(void *, EFI_GUID *, u64 *, void *); EFI_STATUS (*SetInfo)(void *, EFI_GUID *, u64, void *); EFI_STATUS (*Flush)(void *);
} EFI_FILE;
typedef struct { u64 Rev; EFI_STATUS (*OpenVolume)(void *, EFI_FILE **); } EFI_SFS;
typedef struct { u32 MediaId; u8 Removable, Present, LogicalPartition, ReadOnly, WriteCaching; u32 BlockSize, IoAlign; u64 LastBlock; } BLK_MEDIA;
typedef struct { u64 Rev; BLK_MEDIA *Media; void *Reset; EFI_STATUS (*Read)(void *, u32, u64 lba, u64 bytes, void *); EFI_STATUS (*Write)(void *, u32, u64 lba, u64 bytes, void *); EFI_STATUS (*Flush)(void *); } EFI_BLK;
typedef struct { u32 Rev; EFI_HANDLE Parent; EFI_ST *ST; EFI_HANDLE Device; EFI_DP *Path; void *res; u32 OptSize; void *Opt; void *Base; u64 Size; int CodeType, DataType; void *Unload; } EFI_LOADED;
typedef struct { EFI_GUID Interface; EFI_STATUS (*Inquiry)(void *, void *, u32 *); EFI_STATUS (*Identify)(void *, void *, u32 *); void *Sense, *WhichIde; } EFI_DISKINFO;

#define G_LOADED  {0x5B1B31A1,0x9562,0x11d2,{0x8E,0x3F,0x00,0xA0,0xC9,0x69,0x72,0x3B}}
#define G_GOP     {0x9042a9de,0x23dc,0x4a38,{0x96,0xfb,0x7a,0xde,0xd0,0x80,0x51,0x6a}}
#define G_EDID    {0xbd8c1056,0x9f36,0x44ec,{0x92,0xa8,0xa6,0x33,0x7f,0x81,0x79,0x86}}
#define G_CONINEX {0xdd9e7534,0x7762,0x4698,{0x8c,0x14,0xf5,0x85,0x17,0xa6,0x25,0xaa}}
#define G_SFS     {0x964e5b22,0x6459,0x11d2,{0x8e,0x39,0x00,0xa0,0xc9,0x69,0x72,0x3b}}
#define G_FINFO   {0x09576e92,0x6d3f,0x11d2,{0x8e,0x39,0x00,0xa0,0xc9,0x69,0x72,0x3b}}
#define G_FSINFO  {0x09576e93,0x6d3f,0x11d2,{0x8e,0x39,0x00,0xa0,0xc9,0x69,0x72,0x3b}}
#define G_BLK     {0x964e5b21,0x6459,0x11d2,{0x8e,0x39,0x00,0xa0,0xc9,0x69,0x72,0x3b}}
#define G_DP      {0x09576e91,0x6d3f,0x11d2,{0x8e,0x39,0x00,0xa0,0xc9,0x69,0x72,0x3b}}
#define G_GLOBAL  {0x8BE4DF61,0x93CA,0x11d2,{0xAA,0x0D,0x00,0xE0,0x98,0x03,0x2B,0x8C}}
#define G_DISKINFO {0xd432a67f,0x14dc,0x484b,{0xb3,0xbb,0x3f,0x02,0x91,0x84,0x93,0x27}}
#define G_NVME    {0x52c78312,0x8edc,0x4233,{0x98,0xf2,0x1a,0x1a,0xa5,0xe3,0x88,0xa5}}
#define G_MEMATTR {0xf4560cf6,0x40ec,0x4b4a,{0xa1,0x92,0xbf,0x1d,0x57,0xd0,0xb1,0x89}}

extern EFI_HANDLE IH; extern EFI_ST *ST; extern EFI_BS *BS;
void *proto(EFI_HANDLE h, EFI_GUID g);         /* HandleProtocol, 0 if missing */
void *locate(EFI_GUID g);                      /* LocateProtocol, 0 if missing */
#endif
