/* What Chromium (Discord) needs of Linux beside what Firefox does, call by call: this has to say the same on a Linux PC and on the layer of sildenOS.
 *   gcc -O1 -o lx_calls tests/host/lx_calls.c -lpthread; ./lx_calls <a folder to write in>
 *   lx_host -r <root> -d 1 /home/.discord/lx_calls /home/.discord          (tests/host/lx_host.c) */
#define _GNU_SOURCE
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <ifaddrs.h>
#include <netinet/in.h>
#include <pthread.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/epoll.h>
#include <sys/eventfd.h>
#include <sys/inotify.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/resource.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <unistd.h>
static int bad; static void is(const char *w, long got, long want) { if (got != want) bad++, printf("  BAD  %s: %ld, not %ld\n", w, got, want); } static void ok(const char *w) { printf("  ok   %s\n", w); }
static long no(long r) { return r < 0 ? -errno : r; }
static void *naps(void *x) { pause(); return x; }
static void threads(void) {
    struct stat s; pthread_t t; char p[60]; int i; pid_t c; is("one thread", stat("/proc/self/task", &s) ? -1 : s.st_nlink, 3); if (!(c = fork())) { pthread_create(&t, 0, naps, 0); usleep(50000); stat("/proc/self/task", &s); _exit(s.st_nlink); } waitpid(c, &i, 0); is("two threads", WEXITSTATUS(i), 4);
    snprintf(p, 60, "/proc/self/task/%d/", getpid()); is("its own", no(stat(p, &s)), 0); is("a thread that is not there", no(stat("/proc/self/task/4194000", &s)), -ENOENT); ok("/proc/self/task");
}
static void files(const char *d) {
    struct stat s, z; char p[300], q[300], l[300]; int f, g, n; is("memfd_create with nonsense", no(memfd_create("x", ~0u)), -EINVAL); is("eventfd2 with nonsense", no(eventfd(0, ~0)), -EINVAL);
    snprintf(p, 300, "%s/gone", d); f = open(p, O_RDWR | O_CREAT | O_EXCL, 0600); is("write", write(f, "hello", 5), 5); unlink(p); snprintf(q, 300, "/proc/self/fd/%d", f); is("stat of a file without a name", no(stat(q, &s)), 0); fstat(f, &z); is("the same file", s.st_ino == z.st_ino && s.st_size == 5, 1); close(f);
    f = open("/dev/shm/lx_calls", O_RDWR | O_CREAT, 0600); if (write(f, "hello", 5) != 5) bad++; snprintf(q, 300, "/proc/self/fd/%d", f); g = open(q, O_RDONLY); is("opened again, only to read", g >= 0, 1); unlink("/dev/shm/lx_calls"); is("read", read(g, l, 9), 5); is("not to write", no(write(g, "x", 1)), -EBADF); close(f); close(g); ok("files without a name");
    snprintf(p, 300, "%s/folder", d); snprintf(q, 300, "%s/link", d); unlink(q); mkdir(p, 0755); is("symlink", no(symlink("folder", q)), 0); n = readlink(q, l, 300); is("readlink", n == 6 && !memcmp(l, "folder", 6), 1); is("lstat", lstat(q, &s) ? -1 : S_ISLNK(s.st_mode), 1); is("stat", stat(q, &s) ? -1 : S_ISDIR(s.st_mode), 1);
    snprintf(l, 300, "%s/link/file: \"a\"", d); f = open(l, O_CREAT | O_WRONLY, 0644); is("a file with letters that FAT has not", f >= 0, 1); snprintf(q, 300, "%s/moved", d); is("its folder moves", no(rename(p, q)), 0); is("written after that", write(f, "abc", 3), 3); close(f); snprintf(l, 300, "%s/moved/file: \"a\"", d); is("found in the new place", stat(l, &s) ? -1 : s.st_size, 3); unlink(l); rmdir(q); snprintf(q, 300, "%s/link", d); is("a link to nothing", no(stat(q, &s)), -ENOENT); unlink(q); is("gone", no(lstat(q, &s)), -ENOENT); ok("links and names");
}
static void local(void) {
    struct sockaddr_in a = { .sin_family = AF_INET, .sin_addr.s_addr = htonl(INADDR_LOOPBACK) }, b, c; socklen_t n = sizeof b; int l = socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0), k = socket(AF_INET, SOCK_STREAM, 0), g, one = 1; char t[20]; struct pollfd p; pid_t kid;
    setsockopt(l, SOL_SOCKET, SO_REUSEADDR, &one, 4); is("bind", no(bind(l, (void *)&a, sizeof a)), 0); is("listen", no(listen(l, 5)), 0); getsockname(l, (void *)&b, &n); is("it got a port", ntohs(b.sin_port) > 1023, 1); is("getsockname", b.sin_addr.s_addr == a.sin_addr.s_addr, 1); { int m = socket(AF_INET, SOCK_STREAM, 0); is("the same port twice", no(bind(m, (void *)&b, sizeof b)), -EADDRINUSE); close(m); }
    if (!(kid = fork())) { g = connect(k, (void *)&b, sizeof b); n = sizeof c; getpeername(k, (void *)&c, &n); if (g || c.sin_port != b.sin_port || write(k, "over", 4) != 4 || read(k, t, 20) != 5) _exit(1); _exit(0); }
    close(k); p.fd = l; p.events = POLLIN; is("somebody comes", poll(&p, 1, 5000), 1); n = sizeof c; g = accept4(l, (void *)&c, &n, SOCK_CLOEXEC); is("accept", g >= 0 && c.sin_family == AF_INET && c.sin_addr.s_addr == a.sin_addr.s_addr && n == sizeof c, 1); is("read", read(g, t, 20), 4); is("write", write(g, "hello", 5), 5); waitpid(kid, &one, 0); is("the other one", one, 0); is("the end", read(g, t, 20), 0); close(g); close(l);
    k = socket(AF_INET, SOCK_STREAM, 0); is("nobody there", no(connect(k, (void *)&b, sizeof b)), -ECONNREFUSED); close(k); ok("a server at 127.0.0.1");
}
static void who(void) {
    int v[2], one = 1; struct ucred u; socklen_t n = sizeof u; pid_t kid; char b[8], ctl[CMSG_SPACE(sizeof u)]; struct iovec io = { b, 8 }; struct msghdr m = { .msg_iov = &io, .msg_iovlen = 1, .msg_control = ctl, .msg_controllen = sizeof ctl }; struct cmsghdr *h; struct sockaddr_un a = { AF_UNIX, "" }; int l = socket(AF_UNIX, SOCK_STREAM, 0), g;
    socketpair(AF_UNIX, SOCK_DGRAM, 0, v); is("SO_PEERCRED of a pair", getsockopt(v[0], SOL_SOCKET, SO_PEERCRED, &u, &n) ? -1 : u.pid == getpid(), 1); setsockopt(v[0], SOL_SOCKET, SO_PASSCRED, &one, 4); if (!(kid = fork())) _exit(write(v[1], "x", 1) != 1); is("recvmsg", recvmsg(v[0], &m, 0), 1); h = CMSG_FIRSTHDR(&m); is("SCM_CREDENTIALS", h && h->cmsg_type == SCM_CREDENTIALS && ((struct ucred *)CMSG_DATA(h))->pid == kid, 1); waitpid(kid, 0, 0);
    snprintf(a.sun_path + 1, 90, "lx_calls"); bind(l, (void *)&a, 20); listen(l, 1); if (!(kid = fork())) { g = socket(AF_UNIX, SOCK_STREAM, 0); if (connect(g, (void *)&a, 20)) _exit(1); n = sizeof u; getsockopt(g, SOL_SOCKET, SO_PEERCRED, &u, &n); _exit(u.pid != getppid()); } g = accept(l, 0, 0); n = sizeof u; getsockopt(g, SOL_SOCKET, SO_PEERCRED, &u, &n); is("SO_PEERCRED of who came", u.pid, kid); waitpid(kid, &one, 0); is("and of who listens", one, 0); ok("who is on the other side");
    /* one side has ended its writing, the other goes away, then the first: many times, so that memory given back twice shows */
    { int i, k, v[2], w[8][2]; char b[8]; for (i = 0; i < 400; i++) { for (k = 0; k < 8; k++) socketpair(AF_UNIX, SOCK_STREAM, 0, w[k]), no(shutdown(w[k][0], SHUT_WR)), is("its end", read(w[k][1], b, 8), 0), no(write(w[k][1], "ab", 2)), is("the other way", read(w[k][0], b, 8), 2); for (k = 0; k < 8; k++) close(w[k][1]); socketpair(AF_UNIX, SOCK_STREAM, 0, v); for (k = 0; k < 8; k++) close(w[k][0]); no(write(v[0], "cd", 2)); is("and a new pair", read(v[1], b, 8), 2); close(v[0]); close(v[1]); }
      /* the other end is in a message that nobody reads any more */
      for (i = 0; i < 200; i++) { char cb[CMSG_SPACE(4)]; struct iovec io = { "x", 1 }; struct msghdr m = { 0 }; struct cmsghdr *c; socketpair(AF_UNIX, SOCK_STREAM, 0, v); m.msg_iov = &io; m.msg_iovlen = 1; m.msg_control = cb; m.msg_controllen = sizeof cb; c = CMSG_FIRSTHDR(&m); c->cmsg_level = SOL_SOCKET; c->cmsg_type = SCM_RIGHTS; c->cmsg_len = CMSG_LEN(4); memcpy(CMSG_DATA(c), &v[0], 4); no(sendmsg(v[0], &m, 0)); close(v[0]); close(v[1]); } } ok("sockets that end one side at a time");
}
static char heard[4096]; static int ears(int f) { static char b[8192]; struct pollfd p = { f, POLLIN }; int n, i, c = 0; heard[0] = 0; while (poll(&p, 1, 50) == 1 && (n = read(f, b, sizeof b)) > 0) for (i = 0; i < n; ) { struct inotify_event *e = (void *)(b + i); sprintf(heard + strlen(heard), "%x%s%s ", e->mask, e->len ? ":" : "", e->len ? e->name : ""); c++; i += sizeof *e + e->len; } return c; }
static void hears(int f, const char *w, const char *want) { ears(f); if (strcmp(heard, want)) bad++, printf("  BAD  %s: \"%s\", not \"%s\"\n", w, heard, want); }
static void watch(const char *d) {
    char p[300], q[300]; int f = inotify_init1(IN_NONBLOCK | IN_CLOEXEC), w, g; is("inotify_init1", f >= 0, 1); if (f < 0) return; snprintf(p, 300, "%s/w", d); mkdir(p, 0755); w = inotify_add_watch(f, p, IN_CREATE | IN_DELETE | IN_MODIFY | IN_CLOSE_WRITE | IN_MOVE | IN_DELETE_SELF); is("a watch", w > 0, 1); is("the same again", inotify_add_watch(f, p, IN_CREATE | IN_DELETE | IN_MODIFY | IN_CLOSE_WRITE | IN_MOVE | IN_DELETE_SELF), w); is("nothing there", no(inotify_add_watch(f, "/nowhere", IN_CREATE)), -ENOENT); is("nothing yet", no(read(f, q, 300)), -EAGAIN);
    snprintf(q, 300, "%s/w/a", d); g = open(q, O_CREAT | O_WRONLY, 0644); if (write(g, "1", 1) + write(g, "2", 1) != 2) bad++; close(g); hears(f, "a new file", "100:a 2:a 8:a "); snprintf(p, 300, "%s/w/b", d); rename(q, p); hears(f, "a new name", "40:a 80:b "); unlink(p); hears(f, "deleted", "200:b "); snprintf(p, 300, "%s/w/dir", d); mkdir(p, 0755); hears(f, "a folder", "40000100:dir "); rmdir(p); hears(f, "and gone", "40000200:dir ");
    snprintf(p, 300, "%s/w", d); g = 0; ears(f); rmdir(p); hears(f, "the folder itself", "400 8000 "); is("no watch any more", no(inotify_rm_watch(f, w)), -EINVAL); close(f); ok("inotify");
}
static void net(void) {
    struct ifaddrs *a = 0, *i; int lo = 0, own = 0; is("getifaddrs", no(getifaddrs(&a)), 0); for (i = a; i; i = i->ifa_next) if (i->ifa_addr && i->ifa_addr->sa_family == AF_INET) { u_int32_t x = ntohl(((struct sockaddr_in *)i->ifa_addr)->sin_addr.s_addr); if (x == 0x7F000001) lo++; else own++; } is("127.0.0.1", lo, 1); printf("       %d other addresses\n", own); if (a) freeifaddrs(a);
    { struct sockaddr_in b = { .sin_family = AF_INET }; socklen_t n = sizeof b; int u = socket(AF_INET, SOCK_DGRAM, 0), v; is("bind", no(bind(u, (void *)&b, sizeof b)), 0); getsockname(u, (void *)&b, &n); is("a port", b.sin_port != 0, 1); v = socket(AF_INET, SOCK_DGRAM, 0); is("the same twice", no(bind(v, (void *)&b, sizeof b)), -EADDRINUSE); is("SO_TYPE", getsockopt(u, SOL_SOCKET, SO_TYPE, &v, &n) ? -1 : v, SOCK_DGRAM); close(u); }
    { struct sockaddr_in b = { .sin_family = AF_INET, .sin_port = htons(45454) }, z; socklen_t n = sizeof z; const char *e = getenv("LX_ECHO"); int u = socket(AF_INET, SOCK_DGRAM, 0), i; char t[64]; struct pollfd p = { u, POLLIN }; if (e) { inet_pton(AF_INET, e, &b.sin_addr); for (i = 0; i < 3; i++) sprintf(t, "call %d", i), is("sendto", no(sendto(u, t, 6, 0, (void *)&b, sizeof b)), 6); for (i = 0; i < 3; i++) { memset(t, 0, 64); is("an answer", poll(&p, 1, 3000), 1); is("its length", recvfrom(u, t, 64, MSG_DONTWAIT, (void *)&z, &n), 6); is("from there", z.sin_addr.s_addr == b.sin_addr.s_addr && z.sin_port == b.sin_port && t[0] == 'C', 1); } ok("datagrams"); } close(u); }
    ok("the network's addresses");
}
int main(int c, char **v) { const char *d = c > 1 ? v[1] : "/tmp"; setvbuf(stdout, 0, _IONBF, 0); threads(); files(d); local(); who(); if (c < 3) watch(d), net(); printf(bad ? "%d BAD\n" : "ALL PASSED\n", bad); return bad != 0; }
