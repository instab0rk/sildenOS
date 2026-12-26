/* A pretend player for tests/vm/film.py: runs in the Linux behind the WEB tab instead of Firefox, draws a strip anew at every beat it gets (a
 * strip, because the emulator is too slow for whole pictures; or only n times a second: film 30), and says how even the beat was. Built with wayland-scanner's xdg-shell files, see film.py */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/mman.h>
#include <sys/resource.h>
#include <wayland-client.h>
#include "xdg-shell.h"
static struct wl_compositor *comp; static struct wl_shm *shm; static struct xdg_wm_base *base; static struct wl_surface *surf; static int W, H, ready, beat = 1, nbuf;
static struct { struct wl_buffer *b; unsigned *p; int busy, w, h; } buf[4];
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1e3 + t.tv_nsec / 1e6; }
static void glob(void *d, struct wl_registry *r, unsigned n, const char *i, unsigned v) {
    if (!strcmp(i, "wl_compositor")) comp = wl_registry_bind(r, n, &wl_compositor_interface, 4); if (!strcmp(i, "wl_shm")) shm = wl_registry_bind(r, n, &wl_shm_interface, 1);
    if (!strcmp(i, "xdg_wm_base")) base = wl_registry_bind(r, n, &xdg_wm_base_interface, 1);
}
static void gone(void *d, struct wl_registry *r, unsigned n) {} static const struct wl_registry_listener rl = { glob, gone };
static void ping(void *d, struct xdg_wm_base *b, unsigned s) { xdg_wm_base_pong(b, s); } static const struct xdg_wm_base_listener bl = { ping };
static void conf(void *d, struct xdg_surface *x, unsigned s) { xdg_surface_ack_configure(x, s); ready = 1; } static const struct xdg_surface_listener xl = { conf };
static void size(void *d, struct xdg_toplevel *t, int w, int h, struct wl_array *a) { if (w && h) W = w, H = h; } static void bye(void *d, struct xdg_toplevel *t) { exit(0); } static const struct xdg_toplevel_listener tl = { size, bye };
static void rel(void *d, struct wl_buffer *b) { *(int *)d = 0; } static const struct wl_buffer_listener ul = { rel };
static void did(void *d, struct wl_callback *c, unsigned t) { wl_callback_destroy(c); beat = 1; } static const struct wl_callback_listener cl = { did };
int main(int c, char **v) {
    int fps = c > 1 ? atoi(v[1]) : 0, n = 0, i, odd = 0; double secs = c > 2 ? atof(v[2]) : 10, t0 = 0, last = 0, next = 0, most = 0; struct rusage u; struct wl_display *d = wl_display_connect(0); struct wl_registry *r; struct xdg_surface *x; struct xdg_toplevel *t;
    if (!d) return 1; r = wl_display_get_registry(d); wl_registry_add_listener(r, &rl, 0); wl_display_roundtrip(d); xdg_wm_base_add_listener(base, &bl, 0); surf = wl_compositor_create_surface(comp); x = xdg_wm_base_get_xdg_surface(base, surf); xdg_surface_add_listener(x, &xl, 0);
    t = xdg_surface_get_toplevel(x); xdg_toplevel_add_listener(t, &tl, 0); xdg_toplevel_set_fullscreen(t, 0); wl_surface_commit(surf); while (!ready) wl_display_dispatch(d); if (!W) W = 1280, H = 720;
    for (;;) {
        double a; while (!beat) if (wl_display_dispatch(d) < 0) return 1; for (;;) { for (i = 0; i < 4 && buf[i].busy; i++); if (i < 4) break; if (wl_display_dispatch(d) < 0) return 1; }
        a = now(); if (fps) { if (a < next) { usleep((next - a) * 1000); a = now(); } next = next ? next + 1000. / fps : a + 1000. / fps; }
        if (!buf[i].b || buf[i].w != W || buf[i].h != H) { int f = memfd_create("film", 0); struct wl_shm_pool *p; if (ftruncate(f, W * H * 4)) return 1; buf[i].p = mmap(0, W * H * 4, PROT_READ | PROT_WRITE, MAP_SHARED, f, 0); p = wl_shm_create_pool(shm, f, W * H * 4); buf[i].b = wl_shm_pool_create_buffer(p, 0, W, H, W * 4, WL_SHM_FORMAT_XRGB8888); wl_buffer_add_listener(buf[i].b, &ul, &buf[i].busy); wl_shm_pool_destroy(p); close(f); buf[i].w = W; buf[i].h = H; }
        { int k, q = W * (H < 24 ? H : 24); unsigned g = (n * 4 & 255) * 0x10101 | 0x404040; for (k = 0; k < q; k++) buf[i].p[k] = g; }
        buf[i].busy = 1; beat = 0; wl_callback_add_listener(wl_surface_frame(surf), &cl, 0); wl_surface_attach(surf, buf[i].b, 0, 0); wl_surface_damage_buffer(surf, 0, 0, W, 24); wl_surface_commit(surf); wl_display_flush(d);
        a = now(); if (!n) t0 = a; else if (a - t0 > 1000) { if (a - last > most) most = a - last; if (a - last > 1.5 * 1000 / (fps ? fps : 60)) odd++; } last = a; n++;
        if (a - t0 > secs * 1000) break;
    }
    getrusage(RUSAGE_SELF, &u); printf("film: %dx%d, %d wanted, %.1f a second, longest pause %.0f ms, %d late, end\n", W, H, fps, (n - 1) * 1000. / (last - t0), most, odd); fflush(stdout); sleep(1); return 0;
}
