/* What usbhid.c (keys and movements) and usbport.c (the ports, and what is done when something stays dead) know together: every part (interface) of every device that the firmware has a handle for */
typedef struct { u8 Type, Req; u16 Value, Index, Len; } Req; typedef struct { u8 Len, Type; u16 Usb; u8 Class, Sub, Proto, Max0; u16 Vid, Pid, Rel; u8 iMan, iProd, iSer, nCfg; } Desc;
typedef struct { u8 Len, Type, Num, Alt, nEp, Class, Sub, Proto, iName; } Iface; typedef struct { u8 Len, Type, Addr, Attr, MaxLo, MaxHi, Interval; } End;
typedef EFI_STATUS (*Heard)(void *data, u64 len, void *ctx, u32 status);
typedef struct { EFI_STATUS (*Control)(void *, Req *, int dir, u32 ms, void *data, u64 len, u32 *st); void *Bulk; EFI_STATUS (*Async)(void *, u8 ep, u8 on, u64 ms, u64 len, Heard fn, void *ctx); EFI_STATUS (*SyncInt)(void *, u8 ep, void *data, u64 *len, u64 ms, u32 *st); void *Iso, *AsyncIso;
    EFI_STATUS (*GetDev)(void *, Desc *), (*GetCfg)(void *, u8 *), (*GetIf)(void *, Iface *), (*GetEp)(void *, u8 i, End *); EFI_STATUS (*GetStr)(void *, u16 lang, u8 id, u16 **s); void *GetLangs; EFI_STATUS (*Reset)(void *); } Io;
/* state: 0 to be looked at, at the time next; 1 nobody's, or given up. dev: the same for all parts of one device. ctl and port: which controller (usbport.c) and which of its ports it hangs at, also behind a hub, or -1. route: the ports of the hubs on the way, four bits each, the one at the PC first. born: when it was first seen */
typedef struct { EFI_HANDLE h; Io *u; u64 born, next, dev; int vid, pid, state, tries, stumbles, ctl, port, route, known; u8 num, cls, sub, proto; const char *why; } Part;
enum { PARTS = 64 }; extern Part part[PARTS]; extern int nparts;
int usb_ctl(Io *u, int type, int req, int val, int idx, void *d, int len);
enum { ON_USB = 24, ON_AIR = 4 };                                        /* how many keyboards and mice there can be: the last ones are on Bluetooth */
int hid_works(u64 dev), hid_keys(void); void hid_leave(u64 dev);         /* what is known of this device: 1 it has sent something, 2 somebody typed on it. How many keyboards there are. Lets go of all its parts */
void usbport_place(Part *p), usbport_where(Part *p, char *o, int n), usbport_look(int slow), usbport_again(void); int usbport_line(char *o, int n);
