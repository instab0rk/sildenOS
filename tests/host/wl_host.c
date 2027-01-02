/* The Wayland server of sildenOS (src/kernel/wl.c) as a program of its own, to try it with real programs without starting sildenOS.
 *   gcc -g -fsanitize=address -DWL_HOST -Isrc/kernel -Itests/host -o wl_host tests/host/wl_host.c src/kernel/wl.c
 *   wl_host <socket> <w> <h>     then a command on each line: m x y | b code on | k code on | t text | w across v120 | f id state x y | p file.ppm | r w h | c text | s seconds | q */
#define _GNU_SOURCE
#include "wl_host.h"
#include "wl.h"
#define KEYMAP_HOST
#include "../../src/kernel/keymap.c"      /* with "us" or "no" as the fourth word: the whole keyboard, as Chromium wants it */
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#include <fcntl.h>
#include <poll.h>
#include <errno.h>
#include <signal.h>
#include <time.h>
#define FD(o) ((int)(long)(o) - 1)
#define OBJ(fd) ((void *)(long)((fd) + 1))
int wlx_read(void *o, u64 at, void *to, unsigned n) { return pread(FD(o), to, n, at) == (ssize_t)n; } void wlx_put(void *o) { close(FD(o)); }
void wlx_free(int on) { (void)on; } void wlx_old(unsigned *p) { free(p); } int wlx_copy(void *o, u64 at, unsigned stride, void *to, unsigned ts, unsigned n, int rows) { int y; for (y = 0; y < rows; y++) if (!wlx_read(o, at + (u64)y * stride, (char *)to + (u64)y * ts, n)) return 0; return 1; }
void *wlx_text(const char *s, int n) { int f = memfd_create("k", 0); if (write(f, s, n) != n) return 0; return OBJ(f); }
int wlx_give(void *o, const void *d, int n) { int r; fcntl(FD(o), F_SETFL, O_NONBLOCK); r = write(FD(o), d, n); return r >= 0 ? r : errno == EAGAIN ? 0 : -1; }
void *wlx_pipe(void **their) { int p[2]; if (pipe(p)) return 0; fcntl(p[0], F_SETFL, O_NONBLOCK); *their = OBJ(p[1]); return OBJ(p[0]); }
int wlx_take(void *o, void *d, int n) { int r = read(FD(o), d, n); return r > 0 ? r : r == 0 ? -1 : errno == EAGAIN ? -2 : -1; }
void wlx_copied(const char *mime, const void *d, unsigned n) { printf("COPIED %s %u: %.60s\n", mime, n, mime[0] == 't' ? (const char *)d : ""); }
unsigned wlx_ms(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000 + t.tv_nsec / 1000000; }
void wlx_log(const char *f, ...) { va_list a; va_start(a, f); vprintf(f, a); va_end(a); }
static struct { int fd; Wl *c; } cs[32];
static void out(int i) {
    static u8 b[65536]; void *f[28]; int n, nf; while (wl_waits(cs[i].c)) { nf = 28; n = wl_out(cs[i].c, b, sizeof b, f, &nf); struct iovec v = { b, n }; char ctl[CMSG_SPACE(28 * 4)]; struct msghdr m = { 0 }; m.msg_iov = &v; m.msg_iovlen = 1;
        if (nf) { struct cmsghdr *h = (void *)ctl; m.msg_control = ctl; m.msg_controllen = CMSG_SPACE(nf * 4); h->cmsg_len = CMSG_LEN(nf * 4); h->cmsg_level = SOL_SOCKET; h->cmsg_type = SCM_RIGHTS; for (int k = 0; k < nf; k++) ((int *)CMSG_DATA(h))[k] = FD(f[k]); } if (sendmsg(cs[i].fd, &m, MSG_NOSIGNAL) < 0) break; for (int k = 0; k < nf; k++) wlx_put(f[k]); } }
static int in(int i) {
    static u8 b[65536]; struct iovec v = { b, sizeof b }; char ctl[CMSG_SPACE(28 * 4)]; struct msghdr m = { 0 }; void *f[28]; int nf = 0; m.msg_iov = &v; m.msg_iovlen = 1; m.msg_control = ctl; m.msg_controllen = sizeof ctl; int n = recvmsg(cs[i].fd, &m, MSG_DONTWAIT); if (n < 0 && errno == EAGAIN) return 1; if (n <= 0) return 0;
    for (struct cmsghdr *h = CMSG_FIRSTHDR(&m); h; h = CMSG_NXTHDR(&m, h)) if (h->cmsg_type == SCM_RIGHTS) for (int k = 0; k < (int)(h->cmsg_len - CMSG_LEN(0)) / 4; k++) f[nf++] = OBJ(((int *)CMSG_DATA(h))[k]); wl_in(cs[i].c, b, n, f, nf); return !wl_dead(cs[i].c); }
static unsigned until; static void typed(const char *s) { static const char *k = "qwertyuiop[]\n\001asdfghjkl;'`\001\\zxcvbnm,./"; for (; *s; s++) { const char *p; int c = *s, sh = 0, code = 0; if (c == ' ') code = 57; else if (c == '-') code = 12; else if (c >= '1' && c <= '9') code = c - '1' + 2; else if (c == '0') code = 11; else { if (c >= 'A' && c <= 'Z') c += 32, sh = 1; if (c == ':') c = ';', sh = 1; if ((p = strchr(k, c))) code = 16 + (p - k); } if (!code) continue; if (sh) wl_key(42, 1); wl_key(code, 1); wl_key(code, 0); if (sh) wl_key(42, 0); } }
static int command(char *s) {
    int a = 0, b = 0, c = 0, d = 0; sscanf(s + 1, "%d %d %d %d", &a, &b, &c, &d); s[strcspn(s, "\n")] = 0;
    switch (*s) { case 'm': wl_motion(a, b); break; case 'b': wl_button(a, b); break; case 'k': wl_key(a, b); break; case 't': typed(s + 2); break; case 'n': typed("\n"); break; case 'g': wl_game(0, a, b); break; case 'w': wl_wheel(a, b, 0); break; case 'W': wl_wheel(a, b, 1); break; case 'f': wl_finger(a, b, c, d); break; case 'r': wl_resize(c, a, b); break; case 'v': wl_front(a); break; case 'c': wl_copy("text/plain", s + 2, strlen(s + 2)); break; case 's': until = wlx_ms() + a; break; case 'x': wl_close_top(a); break; case 'q': return 0; case 'F': wl_first(a); break; case 'V': for (int i = 0; i < WL_VIEWS; i++) { WlView *q = &wl_views[wl_on][i]; if (q->on || !i) printf("VIEW %d on %d y %d %dx%d %s\n", i, q->on, q->y, q->w, q->h, q->title); } printf("PIC %dx%d\n", wl_w, wl_h); break;
    case 'p': { FILE *f = fopen(s + 2, "wb"); fprintf(f, "P6 %d %d 255\n", wl_w, wl_h); for (int i = 0; i < wl_w * wl_h; i++) { u8 q[3] = { wl_pic[i] >> 16, wl_pic[i] >> 8, wl_pic[i] }; fwrite(q, 1, 3, f); } fclose(f); const u32 *p; int w, h, x, y; printf("PICTURE %s windows %d pictures %u cursor %d title %s\n", s + 2, wl_windows(), wl_pictures, wl_cursor(&p, &w, &h, &x, &y), wl_title()); } break; } return 1; }
static int desk_; int main(int argc, char **v) {
    struct sockaddr_un a = { AF_UNIX }; int l = socket(AF_UNIX, SOCK_STREAM, 0), i; static char line[4096]; int nl = 0; unsigned last = 0; setlinebuf(stdout); signal(SIGPIPE, SIG_IGN); strcpy(a.sun_path, v[1]); unlink(v[1]); if (bind(l, (void *)&a, sizeof a) || listen(l, 9)) { perror("bind"); return 1; } chmod(v[1], 0777);
    if (argc > 5) wl_use(desk_ = atoi(v[5]));      /* which desk, as a fifth word: 2 is Steam's */
    wl_start(atoi(v[2]), atoi(v[3]), 60000, argc > 4 ? kbd_keymap_all(*v[4] == 'n') : "xkb_keymap { xkb_keycodes { include \"evdev+aliases(qwerty)\" }; xkb_types { include \"complete\" }; xkb_compat { include \"complete\" }; xkb_symbols { include \"pc+us+inet(evdev)\" }; };"); printf("READY\n");
    for (;;) {
        struct pollfd p[40]; int n = 2, y0, y1; p[0] = (struct pollfd){ l, POLLIN }; p[1] = (struct pollfd){ wlx_ms() >= until ? 0 : -1, POLLIN }; for (i = 0; i < 32; i++) if (cs[i].c) p[n++] = (struct pollfd){ cs[i].fd, POLLIN }; poll(p, n, 4);
        if (p[0].revents) { int f = accept(l, 0, 0); for (i = 0; i < 32 && cs[i].c; i++); if (i < 32 && (cs[i].c = wl_new(desk_))) cs[i].fd = f; else close(f); }
        while (wlx_ms() >= until) { struct pollfd q = { 0, POLLIN }; char ch; if (poll(&q, 1, 0) <= 0) break; if (read(0, &ch, 1) != 1) goto end; line[nl++] = ch; if (ch == '\n') { line[nl] = 0; nl = 0; if (!command(line)) goto end; } }
        for (i = 0; i < 32; i++) if (cs[i].c && !in(i)) { out(i); wl_gone(cs[i].c); close(cs[i].fd); cs[i].c = 0; printf("GONE %d\n", i); } wl_use(desk_); if (wlx_ms() - last >= 16) last = wlx_ms(), wl_tick(), wl_news(&y0, &y1); for (i = 0; i < 32; i++) if (cs[i].c) out(i);
    }
end: for (i = 0; i < 32; i++) if (cs[i].c) wl_gone(cs[i].c), cs[i].c = 0; wl_stop(); return 0;
}
