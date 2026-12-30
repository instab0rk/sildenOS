/* Nonsense for the Wayland server of sildenOS (src/kernel/wl.c): programs that say things in the wrong order, to things that are not there, with odd numbers, while keys, clicks and files come from
 * the other side. Nothing may be read or written outside of its memory.
 *   gcc -g -O1 -fsanitize=address,undefined -fno-sanitize=alignment -DWL_HOST -Isrc/kernel -Itests/host -w -o wl_fuzz tests/host/wl_fuzz.c && ./wl_fuzz <seconds> <seed> */
#include "wl_host.h"
#include "../../src/kernel/wl.c"
#include <time.h>
static u64 rng = 88172645463325252ULL; static u32 rnd(u32 n) { rng ^= rng << 13; rng ^= rng >> 7; rng ^= rng << 17; return n ? (u32)(rng >> 11) % n : 0; }
static long files; static int fmem; int wlx_read(void *o, u64 at, void *to, unsigned n) { if (at + n > 1 << 20 || !rnd(50)) return 0; memset(to, (int)at, n); return 1; } static void *file(void) { files++; return malloc(1); } void wlx_put(void *o) { files--; free(o); } void wlx_free(int on) {} int wlx_copy(void *o, u64 at, unsigned st, void *to, unsigned ts, unsigned n, int rows) { int y; for (y = 0; y < rows; y++) if (!wlx_read(o, at + (u64)y * st, (char *)to + (u64)y * ts, n)) return 0; return 1; }
void *wlx_text(const char *s, int n) { return file(); } int wlx_give(void *o, const void *d, int n) { int k = rnd(4); *(volatile u8 *)d; return k == 0 ? -1 : k == 1 ? 0 : 1 + rnd(n); } void *wlx_pipe(void **their) { *their = file(); return file(); }
int wlx_take(void *o, void *d, int n) { int k = rnd(5); if (k > 1) return -k / 2; k = 1 + rnd(n); memset(d, 65, k); return k; } static long copies; void wlx_copied(const char *m, const void *d, unsigned n) { copies += n + strlen(m); }
static u32 ms_; unsigned wlx_ms(void) { return ms_ += rnd(3); } static long told; void wlx_log(const char *f, ...) { told++; }
enum { NC = 4 }; static Wl *c[NC]; static u8 b[70000]; static int nb; static u32 w[64]; static int nw; static void hello(int k); static void u(u32 x) { if (nw < 60) w[nw++] = x; } static void s(const char *t) { int l = (int)strlen(t) + 1; u(l); memset(w + nw, 0, 40); memcpy(w + nw, t, l); nw += (l + 3) / 4; }
#undef ms_
static void send(int k, u32 id, int op) { u32 h[2]; if (rnd(3000) == 0 && nw) nw--; h[0] = id; h[1] = (u32)(8 + nw * 4) << 16 | op; if (!rnd(3000)) h[1] = rnd(~0u); memcpy(b + nb, h, 8); memcpy(b + nb + 8, w, nw * 4); nb += 8 + nw * 4; nw = 0; }
static u32 odd(void) { static const u32 v[] = { 0, 1, 2, 5, 10, 50, 100, 640, 16384, 0x7fffffff, 0x80000000, 0xffffffff, 0xfffffff0 }; return rnd(3) ? rnd(300) : v[rnd(13)]; }
static const char *const names[] = { "wl_compositor", "wl_subcompositor", "wl_shm", "wl_output", "wl_seat", "xdg_wm_base", "wl_data_device_manager", "zxdg_decoration_manager_v1" };
/* a number of something of this kind that is there (mostly), or a free one */
static u32 one(int k, int kind) { int i, n = 0; u32 r = 0; if (!rnd(800)) return rnd(80); for (i = 0; i < c[k]->n; i++) if (c[k]->o[i] && c[k]->o[i]->kind == kind && !rnd(++n)) r = i; return r; }
/* a surface that is nothing yet; a window's shell that has no role */
static u32 fresh(int k) { int i, n = 0; u32 r = 0; if (!rnd(400)) return one(k, O_SURFACE); for (i = 0; i < c[k]->n; i++) if (c[k]->o[i] && c[k]->o[i]->kind == O_SURFACE && !c[k]->o[i]->u.s->xs && !c[k]->o[i]->u.s->up && !c[k]->o[i]->u.s->role && !rnd(++n)) r = i; return r; }
static u32 bare(int k) { int i, n = 0; u32 r = 0; if (!rnd(400)) return one(k, O_XSURFACE); for (i = 0; i < c[k]->n; i++) if (c[k]->o[i] && c[k]->o[i]->kind == O_XSURFACE && c[k]->o[i]->u.s && !c[k]->o[i]->u.s->role && !rnd(++n)) r = i; return r; }
static u32 spare(int k) { int i; for (i = 11 + rnd(4); i < c[k]->n && c[k]->o[i]; i++); return i; }
static void talk(int k) {                                                      /* one message at a time, so that the next one knows what is there */
    int n = 1 + rnd(30); while (n-- && !c[k]->dead) { void *f[4]; int nf = 0; u32 id = 0, nid = spare(k), x; int op = 0; nb = nw = 0; if (nid > 200) { wl_gone(c[k]); hello(k); return; }
#define S one(k, O_SURFACE)
        switch (rnd(34)) {
        case 0: case 1: u(nid); id = 3; break; case 2: u(nid); id = 3; op = 1; break; case 3: u(nid); u(fresh(k)); u(S); id = 4; break; case 4: u(nid); u(1 << 20); id = 5; f[nf++] = file(); break; case 5: u(nid); id = 7; op = rnd(3); break; case 6: u(nid); id = 8; op = 1; break;
        case 7: case 8: if (!(x = fresh(k))) break; u(nid); u(x); id = 8; op = 2; break; case 9: u(nid); id = 9; break; case 10: u(nid); u(7); id = 9; op = 1; break; case 11: u(nid); id = bare(k); op = 1; break; case 12: u(nid); u(one(k, O_XSURFACE)); u(one(k, O_POSITIONER)); id = w[2] ? bare(k) : 0; op = 2; break;
        case 13: case 14: { u32 a = 1 + rnd(200), h = 1 + rnd(200); u(nid); u(rnd(5000)); u(a); u(h); u(a * 4 + rnd(3) * 4); u(rnd(2)); id = one(k, O_POOL); break; } case 15: case 16: case 17: u(rnd(9) ? one(k, O_BUFFER) : 0); u(odd()); u(odd()); id = S; op = 1; break; case 18: case 19: case 20: case 21: id = S; op = 6; break;
        case 22: u(nid); id = S; op = 3; break; case 23: u(one(k, O_REGION)); id = S; op = 4 + rnd(2); break; case 24: s(rnd(2) ? "text/plain" : "image/png"); id = one(k, O_SOURCE); break; case 25: u(one(k, O_SOURCE)); u(9); id = one(k, O_DEVICE); op = 1; break; case 26: u(rnd(3) ? one(k, O_SOURCE) : 0); u(S); u(rnd(2) ? S : 0); u(9); id = one(k, O_DEVICE); break;
        case 27: { for (x = 0; x < (u32)c[k]->sn && !c[k]->so[x]; x++); id = 0xff000000u + x; op = rnd(5); if (op == 1) { s("text/plain"); f[nf++] = file(); } else if (op == 4) u(7), u(1 << rnd(3)); else if (op == 0) u(1), s("text/plain"); break; } case 28: u(S); id = one(k, O_SUBSURFACE); op = 2 + rnd(2); break; case 29: u(1); u(rnd(4) ? S : 0); u(odd()); u(odd()); id = one(k, O_POINTER); break;
        case 30: u(nid); u(one(k, O_TOPLEVEL)); id = 10; op = 1; break; case 31: { u32 g[] = { O_SURFACE, O_BUFFER, O_POOL, O_REGION, O_XSURFACE, O_TOPLEVEL, O_POPUP, O_SUBSURFACE, O_POSITIONER, O_SOURCE, O_DEVICE, O_POINTER, O_KEYBOARD }; x = rnd(13); id = one(k, g[x]); op = x == 2 || x == 9 || x == 11 ? 1 : x == 10 ? 2 : 0; if (x == 9) op = 1; break; }
        default: do id = 1 + rnd(nid + 3); while (rnd(200) && !(id < (u32)c[k]->n && c[k]->o[id])); op = rnd(14); if (id == 1 || id == 2) op = 9; if (c[k]->n > (int)id && c[k]->o[id] && (c[k]->o[id]->kind == O_SURFACE && op == 1 || c[k]->o[id]->kind == O_POOL || c[k]->o[id]->kind == O_SHM || c[k]->o[id]->kind == O_COMPOSITOR || c[k]->o[id]->kind == O_SURFACE && (op == 4 || op == 5 || op == 3) || c[k]->o[id]->kind == O_SEAT || c[k]->o[id]->kind == O_DDM || (c[k]->o[id]->kind == O_XSURFACE && op < 3) || c[k]->o[id]->kind == O_SUBCOMPOSITOR || c[k]->o[id]->kind == O_WMBASE)) op = 9; for (x = 0; x < 8; x++) u(odd()); } if (!id) { while (nf) wlx_put(f[--nf]); continue; }
        send(k, id, op); { int at = 0; while (at < nb) { int l = rnd(4) ? nb - at : 1 + rnd(nb - at); wl_in(c[k], b + at, l, f, at ? 0 : nf); at += l; } } }
}
static void hello(int k) { int i; if (!(c[k] = wl_new(k & 1))) abort(); nb = 0; u(2); send(k, 1, 1); for (i = 0; i < 8; i++) { nw = 0; u(i + 1); s(names[i]); u(1); u(3 + i); send(k, 2, 0); } wl_in(c[k], b, nb, 0, 0); }
int main(int n, char **v) {
    int k, i, y0, y1; time_t end = time(0) + (n > 1 ? atoi(v[1]) : 20); long rounds = 0, ends = 0, wins = 0; if (n > 2) rng ^= strtoull(v[2], 0, 10) * 0x9E3779B97F4A7C15ULL; for (i = 0; i < 9; i++) rnd(2); wl_use(1); wl_start(500, 300, 60000, "keys"); wl_use(0); wl_start(640, 400, 60000, "keys"); for (k = 0; k < NC; k++) hello(k);
    for (; rounds % 256 || time(0) < end; rounds++) {
        k = rnd(NC); talk(k); wl_use(rnd(2)); switch (rnd(14)) { case 0: wl_motion(rnd(700) - 20, rnd(450) - 20); break; case 1: wl_button(0x110 + rnd(3), rnd(2)); break; case 2: wl_key(rnd(260), rnd(2)); break; case 3: wl_wheel(rnd(2), (int)rnd(400) - 200, rnd(3)); break; case 4: wl_finger(rnd(12) - 1, rnd(4), rnd(640), rnd(400)); break; case 5: if (!rnd(20)) wl_resize(16 + rnd(900), 16 + rnd(700)); break; case 6: wl_copy(rnd(2) ? "text/plain" : "image/png", b, rnd(3000)); break; case 7: wl_leave(); break; case 8: wl_focus(rnd(2)); break; case 9: wl_close_top(); break; default: wl_tick(); wl_news(&y0, &y1); } wins += wl_windows() > 0;
        { const u32 *p; int w, h, x, y; volatile u32 z; if (wl_cursor(&p, &w, &h, &x, &y) == 1) z = p[w * h - 1]; if (wl_title()) z = strlen(wl_title()); }
        for (i = 0; i < NC; i++) { static u8 o[65536]; void *f[28]; int nf, q; while (wl_waits(c[i])) { nf = 28; wl_out(c[i], o, 1 + rnd(65535), f, &nf); for (q = 0; q < nf; q++) wlx_put(f[q]); } if (wl_dead(c[i]) || !rnd(400)) wl_gone(c[i]), ends++, hello(i); }
    }
    wl_stop(); printf("%ld rounds, %ld programs ended, %ld times with a window, %ld bytes copied, files left open: %ld\n", rounds, ends, wins, copies, files); return files != 0;
}
