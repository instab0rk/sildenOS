/* The way to a USB device through its hubs, out of the firmware's path (usbport_place in src/kernel/usbport.c): tests/host/usbway_test.sh */
#include <stdio.h>
#include <string.h>
typedef unsigned char u8; typedef unsigned u32; typedef unsigned long long u64; typedef void *EFI_HANDLE; typedef struct { int a; } EFI_GUID; typedef struct { u8 Type, SubType; unsigned short Len; } EFI_DP; typedef struct { EFI_HANDLE h; u64 dev; int ctl, port, route; } Part; typedef struct { EFI_HANDLE h; } Ctl; static Ctl ct[8]; static int nct = 1;
#define G_DP {0}
static void *proto(EFI_HANDLE h, EFI_GUID g) { return h; } static void find(void) { }
#include "way.h"
static int bad; static u8 b[200]; static int n; static void node(int t, int s, int l, int x, int y) { memset(b + n, 0, l); b[n] = t; b[n + 1] = s; b[n + 2] = l; if (l > 4) b[n + 4] = x; if (l > 5) b[n + 5] = y; n += l; }
static void way(const char *w, const int *p, int k, int port, int route) { Part q; int i; static u64 devs[8]; static int nd; memset(&q, 0, sizeof q); q.h = b; n = 0; node(2, 1, 12, 3, 10); node(1, 1, 6, 0, 13); for (i = 0; i < k; i++) node(3, 5, 6, p[i], i == k - 1 ? 2 : 0); node(0x7f, 0xff, 4, 0, 0); usbport_place(&q); if (q.ctl != 0 || q.port != port || q.route != route) printf("WRONG: %s: port %d, way %x\n", w, q.port, q.route), bad++; for (i = 0; i < nd; i++) if (devs[i] == q.dev) printf("WRONG: %s: the same device as another\n", w), bad++; devs[nd++] = q.dev; }
int main(void) { static u8 c[40]; n = 0; node(2, 1, 12, 3, 10); node(1, 1, 6, 0, 13); node(0x7f, 0xff, 4, 0, 0); memcpy(c, b, n); ct[0].h = c;
    way("at the PC", (int[]){ 9 }, 1, 9, 0); way("at a hub", (int[]){ 9, 2 }, 2, 9, 3); way("at a hub at a hub", (int[]){ 9, 3, 0 }, 3, 9, 0x14); way("five hubs", (int[]){ 1, 0, 1, 2, 3, 4 }, 6, 1, 0x54321); printf(bad ? "%d WRONG\n" : "ALL PASSED\n", bad); return bad != 0; }
