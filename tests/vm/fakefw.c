/* Pretends to be laptop firmware that drives the touchpad and the touch screen itself (tests/vm/takeover.py puts it on the
 * stick as BOOTX64.EFI). It installs two I2C buses (I2C master protocol), and a timer that asks a device on each for
 * reports, as a firmware mouse driver does; the first one moves a pointer (simple pointer protocol). Then it starts the
 * real boot manager, EFI/BOOT/REAL.EFI. With a kernel that has pretend devices (touchpad_live.h) it reads from those, and
 * as real firmware does: LOOP 1 as long as the signal line says that there is something, LOOP 2 until something comes, LOOP 3 until it reaches the device itself. LOOP 4 is a proper
 * driver (driver binding protocol) that ends when its bus is taken away, LOOP 5 hangs at the first touch, 6 is a driver whose end never comes, 7 hangs as long as its bus is taken away, 8 hangs for good as soon as it is. What happens to the requests is written to the serial port. */
#include "../../src/kernel/efi.h"
#define STR(...) { __VA_ARGS__ }
typedef EFI_STATUS St;
typedef struct M { St (*Freq)(struct M *, u64 *), (*Reset)(struct M *), (*Start)(struct M *, u64, void *, EFI_EVENT, St *); void *caps; } M;
typedef struct { char name[8]; u64 pad[6]; M m; u64 base; int addr, busy, served, nobody, ended, other; int on; EFI_HANDLE h; EFI_EVENT done; St st; struct { u64 n; struct { u32 flags, len; u8 *buf; } op[2]; } q; u8 reg[2], in[64]; } Bus;
static Bus bus[2] = { { "pad", .base = 0xFEDC2000, .addr = 0x2c }, { "screen", .base = 0xFEDC3000, .addr = 0x0a } };
typedef struct { u64 magic; int (*waiting)(int k); int (*read)(int k, u8 *b, int n); int version; } Share;
static Share *share;
#ifndef LOOP
#define LOOP 1
#endif
static EFI_BS *BS; static int ticks, moved; static u8 *sp_mode; static u64 mode_[4] = { 1, 1, 0, 0x0101 };
static struct { St (*Reset)(void *, u8); St (*Get)(void *, int *); EFI_EVENT ev; void *mode; } sp;
static void outb(u16 p, u8 v); static u8 inb(u16 p);
asm(".text\noutb:\n movl %ecx,%eax\n xchgl %edx,%eax\n outb %al,%dx\n ret\ninb:\n movl %ecx,%edx\n xorl %eax,%eax\n inb %dx,%al\n ret\n");
static void put(const char *s) { int i; for (; *s; s++) { for (i = 0; i < 100000 && !(inb(0x3fd) & 0x20); i++); outb(0x3f8, *s); } }
static void num(int n) { char b[12]; int i = 11; b[i] = 0; do b[--i] = '0' + n % 10; while (n /= 10); put(b + i); }
static St freq(M *m, u64 *hz) { return 0; } static St reset(M *m) { return 0; }
static St start(M *m, u64 addr, void *req, EFI_EVENT ev, St *st) { *st = 0; if (addr != (u64)bus[m == &bus[1].m].addr) return 1ull << 63 | 2; bus[m == &bus[1].m].served++; if (share->read) { share->read(m == &bus[1].m, bus[m == &bus[1].m].in, 64); } else for (u64 i = 0; i < 64; i++) bus[m == &bus[1].m].in[i] = i ? 0xaa : 10; ((St (*)(EFI_EVENT))BS->SignalEvent)(ev); return 0; }
static void done(EFI_EVENT e, void *c) { Bus *b = c; b->busy = 0; b->ended++; if (b->st == 0 && b->in[0]) { if (b == bus) moved++; } else { int i, z = 0; for (i = 0; i < 64; i++) z |= b->in[i]; if (b->st == 0 && !z) b->nobody++; else b->other++; } }
static void ask(Bus *b) { if (b->busy) { b->other++; return; } b->busy = 1; b->st = 77; b->q.n = 2; b->q.op[0].flags = 0; b->q.op[0].len = 2; b->q.op[0].buf = b->reg; b->q.op[1].flags = 1; b->q.op[1].len = 64; b->q.op[1].buf = b->in; b->reg[0] = 3; b->in[5] = 0x55; if (b->m.Start(&b->m, b->addr, &b->q, b->done, &b->st)) b->busy = 0, b->other++; if (b->reg[0] != 3) b->other++; }
static void tick(EFI_EVENT e, void *c) {
    int i; static int said[2] = { -1, -1 };
    /* 9 and 10, the Lenovo Yoga 6 with the touch screen: asks at level 16 from a callback at level 8, as soon as somebody else answers for the device, until there is something in the answer.
     * 9 ends when it hears of an error, 10 only when it reaches the device itself */
    if (LOOP >= 9 && share->waiting) { static int once; Bus *b = &bus[1]; if (LOOP == 9 && once && !share->waiting(1)) ask(b); else for (;;) { int n = b->served; u64 t = BS->RaiseTPL(16); ask(b); BS->RestoreTPL(t); if (b->served == n) once = 1; if (b->served != n || (b->in[0] && b->in[0] != 0xaa && !b->st) || (LOOP == 9 && b->st)) break; } ask(&bus[0]); goto told; }
    for (i = 0; i < 2; i++) { Bus *b = &bus[i]; if ((LOOP == 4 || LOOP == 6) && !b->on) continue; if (LOOP == 7) while (((M volatile *)&b->m)->Start != start) b->other++; if (LOOP == 8 && b->m.Start != start) for (;;) ((Bus volatile *)b)->other++; if (LOOP == 5 && share->waiting && share->waiting(i)) for (;;) b->other++; if (!share->waiting) ask(b); else while (share->waiting(i)) { ask(b); if (LOOP == 2) while (!b->in[0]) ask(b); if (LOOP == 3) { int n = b->served; while (b->served == n) ask(b); } } }
told:
    if (++ticks % 25) return;
    for (i = 0; i < 2; i++) { int now = bus[i].served != said[i]; static int was[2] = { 1, 1 }; said[i] = bus[i].served;
        if (now != was[i] || !(ticks % 500)) { put("\nFW "); put(bus[i].name); put(now ? " served " : " nobody "); num(bus[i].served); put(" "); num(bus[i].nobody); put(" odd "); num(bus[i].other); put("\n"); } was[i] = now; }
}
static St sp_reset(void *t, u8 x) { return 0; }
static St sp_get(void *t, int *s) { if (moved < 40) return 1ull << 63 | 6; moved = 0; s[0] = 3; s[1] = 0; s[2] = 0; ((u8 *)s)[12] = ((u8 *)s)[13] = 0; return 0; }
/* the driver binding of LOOP 4 */
static EFI_GUID g_m = {0xcd72881f,0x45b5,0x4feb,{0x98,0xc8,0x31,0x3d,0xa8,0x11,0x74,0x62}}; static EFI_HANDLE me;
typedef struct Bind { St (*Supported)(struct Bind *, EFI_HANDLE, void *), (*Start)(struct Bind *, EFI_HANDLE, void *), (*Stop)(struct Bind *, EFI_HANDLE, u64, EFI_HANDLE *); u32 ver; EFI_HANDLE image, h; } Bind;
static int which(EFI_HANDLE h) { return h == bus[0].h ? 0 : h == bus[1].h ? 1 : -1; }
static St b_sup(Bind *b, EFI_HANDLE h, void *p) { return which(h) >= 0 && !bus[which(h)].on ? 0 : 1ull << 63 | 3; }
static St b_start(Bind *b, EFI_HANDLE h, void *p) { void *x; St r = BS->OpenProtocol(h, &g_m, &x, me, h, 0x10); if (r) return r; bus[which(h)].on = 1; put("\nFW driver on "); put(bus[which(h)].name); put("\n"); return 0; }
static St b_stop(Bind *b, EFI_HANDLE h, u64 n, EFI_HANDLE *c) { if (LOOP == 6) { put("\nFW driver does not stop\n"); for (;;) ((Bus volatile *)bus)->other++; } bus[which(h)].on = 0; ((St (*)(EFI_HANDLE, EFI_GUID *, EFI_HANDLE, EFI_HANDLE))BS->CloseProtocol)(h, &g_m, me, h); put("\nFW driver off "); put(bus[which(h)].name); put("\n"); return 0; }
static Bind binding = { b_sup, b_start, b_stop, 0x10 };
u64 efi_main(EFI_HANDLE ih, EFI_ST *st) {
    static EFI_GUID gm = {0xcd72881f,0x45b5,0x4feb,{0x98,0xc8,0x31,0x3d,0xa8,0x11,0x74,0x62}}, gp = {0x31878c87,0x0b75,0x11d5,{0x9a,0x4f,0x00,0x90,0x27,0x3f,0xc1,0x4d}},
        gl = {0x5b1b31a1,0x9562,0x11d2,{0x8e,0x3f,0x00,0xa0,0xc9,0x69,0x72,0x3b}}, gd = {0x09576e91,0x6d3f,0x11d2,{0x8e,0x39,0x00,0xa0,0xc9,0x69,0x72,0x3b}};
    static EFI_GUID gc = {0xd3b36f2b,0xd551,0x11d4,{0x9a,0x46,0x00,0x90,0x27,0x3f,0xc1,0x4d}};
    static u8 path[600]; static u16 file[] = { '\\','E','F','I','\\','B','O','O','T','\\','R','E','A','L','.','E','F','I',0 }; u8 *p; int i, n = 0; EFI_HANDLE img; EFI_EVENT t; void *li; St r;
    BS = st->BS; { u64 a = 0x0E000000; if (BS->AllocatePages(2, 6, 1, &a)) put("FW: no page\n"); share = (Share *)a; share->magic = 0x5746454b4146ull; share->waiting = 0; share->read = 0; }
    for (i = 0; i < 2; i++) { EFI_HANDLE h = 0; bus[i].m.Freq = freq; bus[i].m.Reset = reset; bus[i].m.Start = start; BS->CreateEvent(0x200, 16, done, &bus[i], &bus[i].done);
        r = ((St (*)(EFI_HANDLE *, EFI_GUID *, int, void *))BS->Install)(&h, &gm, 0, &bus[i].m); if (r) put("FW: cannot install\n"); bus[i].h = h; }
    if ((LOOP == 4 || LOOP == 6)) { static EFI_GUID gb = {0x18a031ab,0xb443,0x4d1a,{0xa5,0xc0,0x0c,0x09,0x26,0x1e,0x9f,0x71}}; me = binding.image = binding.h = ih; ((St (*)(EFI_HANDLE *, EFI_GUID *, int, void *))BS->Install)(&ih, &gb, 0, &binding); for (i = 0; i < 2; i++) BS->ConnectController(bus[i].h, 0, 0, 1); }
    { EFI_HANDLE h = 0; sp.Reset = sp_reset; sp.Get = sp_get; sp.mode = mode_; BS->CreateEvent(0x100, 16, (void *)sp_reset, 0, &sp.ev); ((St (*)(EFI_HANDLE *, EFI_GUID *, int, void *))BS->Install)(&h, &gp, 0, &sp);
      ((St (*)(EFI_HANDLE *, EFI_GUID *, int, void *))BS->Install)(&h, &gc, 0, 0); BS->ConnectController(h, 0, 0, 1); }      /* one of the console's pointers, as on a real PC */
    BS->CreateEvent(0x80000200, 8, tick, 0, &t); BS->SetTimer(t, 1, 80000);
    BS->HandleProtocol(ih, &gl, &li); BS->HandleProtocol(((void **)li)[3], &gd, (void **)&p);
    while (p[n] != 0x7f) n += p[n + 2] | p[n + 3] << 8; for (i = 0; i < n; i++) path[i] = p[i];
    path[n] = 4; path[n + 1] = 4; path[n + 2] = 4 + sizeof file; path[n + 3] = 0; for (i = 0; i < (int)sizeof file; i++) path[n + 4 + i] = ((u8 *)file)[i]; n += 4 + sizeof file; path[n] = 0x7f; path[n + 1] = 0xff; path[n + 2] = 4; path[n + 3] = 0;
    r = BS->LoadImage(0, ih, (void *)path, 0, 0, &img); if (r) { put("FW: cannot load the boot manager\n"); return r; }
    put("FW: starting the boot manager\n"); return BS->StartImage(img, 0, 0);
}
