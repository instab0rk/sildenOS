/* nvidia/again.h with a core that is only pretended: it knows what is where, and refuses what is taken, as gpu_vaspace.c does. The program forgets to give back, gives back the wrong address, or takes memory away as a whole.   tests/host/nvidia/again_test.sh */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include "nvtypes.h"
#include "nvstatus.h"
#include "nvos.h"
#include "nv_escape.h"
static int bad, left; static void *get(NvU64 n) { left++; return calloc(1, n); } static void put(void *p) { left--; free(p); } static void say(const char *f, ...) {}
enum { CELLS = 4096 }; static struct { NvHandle c, mem; NvU64 at; } cell[4][CELLS]; static NvHandle owner_[CELLS];      /* 64 KB each, for four clients */
#define RM(c, d, n) core(c, d, n)
static NV_STATUS core(NvU32 cmd, void *d, NvU32 z) {
    if (cmd == NV_ESC_RM_MAP_MEMORY_DMA) { NVOS46_PARAMETERS *m = d; int c = m->hClient & 3, a = (int)(m->dmaOffset >> 16), n = (int)((m->length + 65535) >> 16), i; for (i = a; i < a + n; i++) if (cell[c][i].mem) { m->status = NV_ERR_INVALID_ARGUMENT; return NV_OK; } for (i = a; i < a + n; i++) cell[c][i].mem = m->hMemory, cell[c][i].at = m->dmaOffset; m->status = NV_OK; return NV_OK; }
    if (cmd == NV_ESC_RM_UNMAP_MEMORY_DMA) { NVOS47_PARAMETERS *u = d; int c = u->hClient & 3, a = (int)(u->dmaOffset >> 16), i; if (!cell[c][a].mem || cell[c][a].at != u->dmaOffset || cell[c][a].mem != u->hMemory) { u->status = NV_ERR_OBJECT_NOT_FOUND; return NV_OK; } for (i = a; i < CELLS && cell[c][i].mem && cell[c][i].at == u->dmaOffset; i++) cell[c][i].mem = 0; u->status = NV_OK; return NV_OK; }
    if (cmd == NV_ESC_RM_FREE) { NVOS00_PARAMETERS *f = d; int c = f->hRoot & 3, i; for (i = 0; i < CELLS; i++) if (f->hObjectOld == f->hRoot || cell[c][i].mem == f->hObjectOld) cell[c][i].mem = 0; f->status = NV_OK; } return NV_OK;
}
#include "../../../nvidia/again.h"
#define MUST(x) do { if (!(x) && bad++ < 9) printf("WRONG in line %d: %s\n", __LINE__, #x); } while (0)
int main(void) {
    static struct { NvHandle mem; int a, n; } has[4][300]; int c, i, k, x, y; unsigned s = 5; NvHandle next = 100; long maps = 0, lost = 0;
    for (k = 0; k < 400000; k++) { s = s * 1103515245 + 12345; c = s >> 16 & 3; s = s * 1103515245 + 12345; i = (s >> 12) % 300; s = s * 1103515245 + 12345; x = (s >> 10) % 100;
        if (has[c][i].mem) { if (x < 70) { NVOS47_PARAMETERS u = { 0 }; u.hClient = 0xc0 + c; u.hMemory = has[c][i].mem; u.dmaOffset = (NvU64)has[c][i].a << 16; if (x < 6) u.dmaOffset ^= 0x10000, lost++; place_ask(&has[c], NV_ESC_RM_UNMAP_MEMORY_DMA, &u, sizeof u); if (x >= 6) MUST(u.status == NV_OK); } else if (x < 76) lost++; else { NVOS00_PARAMETERS f = { 0 }; f.hRoot = 0xc0 + c; f.hObjectOld = has[c][i].mem; place_ask(&has[c], NV_ESC_RM_FREE, &f, sizeof f); } has[c][i].mem = 0; }
        else { NVOS46_PARAMETERS m = { 0 }; int a = 1 + (s >> 5) % (CELLS - 40), n = 1 + (s >> 20) % 30, ok = 1; for (y = 0; y < 300; y++) if (has[c][y].mem && a < has[c][y].a + has[c][y].n && has[c][y].a < a + n) ok = 0; if (!ok) continue;      /* a program never asks for what it knows to be in use */
            m.hClient = 0xc0 + c; m.hMemory = ++next; m.hDma = 7; m.dmaOffset = (NvU64)a << 16; m.length = (NvU64)n << 16; place_ask(&has[c], NV_ESC_RM_MAP_MEMORY_DMA, &m, sizeof m); MUST(m.status == NV_OK); maps++; has[c][i].mem = next; has[c][i].a = a; has[c][i].n = n; for (y = a; y < a + n; y++) MUST(cell[c][y].mem == next); }
        if (k % 997 == 0) for (c = 0; c < 4; c++) for (i = 0; i < 300; i++) if (has[c][i].mem) for (y = 0; y < has[c][i].n; y++) MUST(cell[c][has[c][i].a + y].mem == has[c][i].mem);      /* nothing that is in use was taken away */
        if (k % 90001 == 90000) { c = k & 3; NVOS00_PARAMETERS f = { 0 }; f.hRoot = f.hObjectOld = 0xc0 + c; place_ask(&has[c], NV_ESC_RM_FREE, &f, sizeof f); memset(has[c], 0, sizeof has[c]); } }
    printf("%ld times memory, %ld times forgotten or given back wrongly, %d times helped\n", maps, lost, again_); MUST(again_ > 100); for (c = 0; c < 4; c++) place_all(&has[c], 0); MUST(!left && !nplaces); puts(bad ? "FAILED" : "ALL PASSED"); return bad != 0;
}
