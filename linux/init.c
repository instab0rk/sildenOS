/* The only program in the small Linux of "linux test": says what it finds, measures, and switches off. gcc -O2 -static -pthread */
#define _GNU_SOURCE
#include <pthread.h>
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/io.h>
#include <sys/mman.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <sys/utsname.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include <fcntl.h>
#include <dirent.h>
#include <stdint.h>
#include <poll.h>
#include <net/if.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <arpa/inet.h>
#include <linux/if_packet.h>
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec / 1e9; }
static volatile double sink;
static void *work(void *a) { long i, n = 60000000; double x = (long)a; if (a) { cpu_set_t s; CPU_ZERO(&s); CPU_SET((long)a - 1, &s); sched_setaffinity(0, sizeof s, &s); } for (i = 0; i < n; i++) x = x * 1.0000001 + .5; sink = x; return 0; }
static void line(const char *f, const char *k) { FILE *p = fopen(f, "r"); char b[300]; size_t n = strlen(k); if (!p) return; while (fgets(b, sizeof b, p)) if (!strncmp(b, k, n)) { char *c = strchr(b, ':'); printf("  %-12s%s", k, c ? c + 2 : b); break; } fclose(p); }
static void end(int n) { fflush(stdout); usleep(100000); ioperm(0x5D0, 1, 1); outb(n, 0x5D0); for (;;) pause(); }
/* ---- a real PCI device was handed over (src/kernel/pass.c, "linux test pci"): do its memory accesses and interrupts work, and does it stay inside this Linux? ---- */
static void show(const char *f, const char *k, const char *k2) { FILE *p = fopen(f, "r"); char b[600]; if (!p) return; while (fgets(b, sizeof b, p)) if (strstr(b, k) || strstr(b, k2)) printf("  %s", b); fclose(p); }
static int text(const char *f, char *b, int n) { int h = open(f, O_RDONLY), k = h < 0 ? 0 : read(h, b, n - 1); if (h >= 0) close(h); if (k < 0) k = 0; b[k] = 0; if (k && b[k - 1] == '\n') b[k - 1] = 0; return k; }
static int card(const char *n) {                                              /* asks QEMU's router who it is, 2000 times */
    int s = socket(AF_PACKET, SOCK_RAW, htons(0x0806)), i, k, got = 0; struct ifreq r; struct sockaddr_ll a; unsigned char f[60], b[2000], m[6]; double t; char p[200], c[8] = ""; if (s < 0) return 0;
    memset(&r, 0, sizeof r); strncpy(r.ifr_name, n, 15); ioctl(s, SIOCGIFFLAGS, &r); r.ifr_flags |= IFF_UP; ioctl(s, SIOCSIFFLAGS, &r); snprintf(p, sizeof p, "/sys/class/net/%s/carrier", n); for (i = 0; i < 100 && *c != '1'; i++) usleep(100000), text(p, c, 8);
    ioctl(s, SIOCGIFHWADDR, &r); memcpy(m, r.ifr_hwaddr.sa_data, 6); ioctl(s, SIOCGIFINDEX, &r); memset(&a, 0, sizeof a); a.sll_family = AF_PACKET; a.sll_ifindex = r.ifr_ifindex; a.sll_protocol = htons(0x0806); bind(s, (void *)&a, sizeof a);
    memset(f, 0, 60); memset(f, 255, 6); memcpy(f + 6, m, 6); memcpy(f + 12, "\x08\x06\0\x01\x08\0\x06\x04\0\x01", 10); memcpy(f + 22, m, 6); memcpy(f + 28, "\x0a\0\x02\x0f", 4); memcpy(f + 38, "\x0a\0\x02\x02", 4);
    t = now(); for (i = 0; i < 2000; i++) { struct pollfd q = { s, POLLIN, 0 }; if (write(s, f, 60) != 60) usleep(1000); while (poll(&q, 1, 100) == 1) { k = read(s, b, sizeof b); if (k > 40 && b[21] == 2 && !memcmp(b + 28, "\x0a\0\x02\x02", 4)) { got++; break; } } if (i == 50 && !got) break; }
    printf("  network     %s: %d of 2000 answers, %.0f us each\n", n, got, (now() - t) / (got ? got : 1) * 1e6); close(s); return got > 1990;
}
static uint64_t phys(void *p) { uint64_t e = 0; int h = open("/proc/self/pagemap", O_RDONLY); pread(h, &e, 8, (uintptr_t)p / 4096 * 8); close(h); return (e & ((1ull << 55) - 1)) << 12 | ((uintptr_t)p & 4095); }
static volatile uint32_t *E; static int dma(uint64_t from, uint64_t to, int out) { double t = now(); *(volatile uint64_t *)(E + 32) = from; *(volatile uint64_t *)(E + 34) = to; *(volatile uint64_t *)(E + 36) = 4096; *(volatile uint64_t *)(E + 38) = 1 | (out ? 2 : 0); while (E[38] & 1) if (now() - t > 2) return 0; return 1; }
static int resched(void) { char b[9000], *k; int h = open("/proc/interrupts", O_RDONLY), n = 0, m; while ((m = read(h, b + n, sizeof b - 1 - n)) > 0) n += m; close(h); b[n] = 0; k = strstr(b, "RES:"); return k ? atoi(k + 4) : 0; }
static int edu(const char *dir) {                                             /* QEMU's device for teaching: copies memory to where it is told */
    char f[300]; int h, bad = 0, i; uint16_t c = 6; uint32_t *p = mmap(0, 8192, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_POPULATE, -1, 0), *q = p + 1024; char b[1200], *k; uint64_t away; mlock(p, 8192);
    snprintf(f, sizeof f, "%s/enable", dir); h = open(f, O_WRONLY); write(h, "1", 1); close(h); snprintf(f, sizeof f, "%s/config", dir); h = open(f, O_RDWR); pwrite(h, &c, 2, 4); close(h); snprintf(f, sizeof f, "%s/resource0", dir); h = open(f, O_RDWR | O_SYNC); E = mmap(0, 1 << 20, PROT_READ | PROT_WRITE, MAP_SHARED, h, 0); if (E == MAP_FAILED) { printf("  edu         no registers\n"); return 0; }
    E[1] = 0x12345678; if (E[1] != ~0x12345678u) bad = 1; for (i = 0; i < 1024; i++) p[i] = i * 77 + 5; dma(phys(p), 0x40000, 0); dma(0x40000, phys(q), 1); if (memcmp(p, q, 4096)) bad = 1; printf("  edu         %x, copies memory there and back: %s\n", E[0], bad ? "WRONG" : "correct");
    text("/proc/cmdline", b, sizeof b); if ((k = strstr(b, "away="))) { away = strtoull(k + 5, 0, 16); dma(0x40000, away, 1); dma(away, 0x40000, 0); memset(q, 0x55, 4096); dma(0x40000, phys(q), 1); printf("  edu         tried to write to %llx, outside, and to read: %s\n", (unsigned long long)away, q[5] == 0x4E444C53 ? "IT GOT IT" : "nothing came"); if (q[5] == 0x4E444C53) bad = 1; }
    /* no driver here knows this device, so its MSI is aimed at a number that Linux counts anyway and that does no harm: "look whether another program shall run" (253) on core 0 */
    { uint8_t c[256]; int at, n, was; uint32_t a = 0xFEE00000, z = 0; uint16_t v = 253, on; snprintf(f, sizeof f, "%s/config", dir); h = open(f, O_RDWR); pread(h, c, 64, 0); for (at = c[0x34]; at && pread(h, c, 24, at) > 0 && c[0] != 5; at = c[1]); if (at) { int wide = c[2] >> 7 & 1; memcpy(&on, c + 2, 2); pwrite(h, &a, 4, at + 4); if (wide) pwrite(h, &z, 4, at + 8); pwrite(h, &v, 2, at + (wide ? 12 : 8)); on |= 1; pwrite(h, &on, 2, at + 2);
        { int all = 200, lost = 0, late = 0; double most = 0; if ((k = strstr(b, "msi="))) all = atoi(k + 4);      /* one at a time, each is waited for: two that come together may count as one, but one alone must never get lost */
            for (i = n = 0; i < all; i++) { double t = now(), d; was = resched(); E[0x60 / 4] = 1; while (resched() == was && now() - t < .3) usleep(100); d = now() - t; if (resched() == was) lost++; else { n++; if (d > .003) late++; if (d > most) most = d; } E[0x64 / 4] = 1; }
            on &= ~1; pwrite(h, &on, 2, at + 2); was = resched(); for (i = 0; i < 50; i++) { E[0x60 / 4] = 1; usleep(3000); E[0x64 / 4] = 1; } was = resched() - was;
            printf("  edu         %d interrupts by MSI: %d came, %d after more than 3 ms, the slowest after %.1f ms; 50 with MSI off: %d\n", all, n, late, most * 1e3, was); if (lost || was > 30) bad = 1; } } close(h); }
    return !bad;
}
static int pci(void) {
    DIR *d = opendir("/sys/bus/pci/devices"); struct dirent *e; int ok = 1, n = 0; char f[400], v[20], w[20], c[20]; if (!d) return 1;
    while ((e = readdir(d))) { DIR *g; struct dirent *x; char dir[300]; if (e->d_name[0] == '.') continue; snprintf(dir, sizeof dir, "/sys/bus/pci/devices/%s", e->d_name); snprintf(f, sizeof f, "%s/vendor", dir); text(f, v, 20); snprintf(f, sizeof f, "%s/device", dir); text(f, w, 20); snprintf(f, sizeof f, "%s/class", dir); text(f, c, 20); printf("  pci         %s %s %s class %s\n", e->d_name, v, w, c); if (!strcmp(c, "0x060000")) continue; n++;
        snprintf(f, sizeof f, "%s/net", dir); if ((g = opendir(f))) { while ((x = readdir(g))) if (x->d_name[0] != '.' && !card(x->d_name)) ok = 0; closedir(g); }
        if (!strcmp(v, "0x1234") && !edu(dir)) ok = 0; if (text("/proc/cmdline", (char[1200]){ 0 }, 1200)) { char l[1200]; text("/proc/cmdline", l, sizeof l); if (strstr(l, "again=1")) { int h; snprintf(f, sizeof f, "%s/reset", dir); h = open(f, O_WRONLY); if (h >= 0) { printf("  reset       %s: %s\n", e->d_name, write(h, "1", 1) == 1 ? "done" : "FAILED"); close(h); snprintf(f, sizeof f, "%s/net", dir); if ((g = opendir(f))) { while ((x = readdir(g))) if (x->d_name[0] != '.' && !card(x->d_name)) ok = 0; closedir(g); } } } } }
    closedir(d); if (n) show("/proc/interrupts", "PCI-MSI", "eth"), printf("  devices     %s\n", ok ? "all correct" : "WRONG"); return ok;
}
int main(void) {
    struct utsname u; int i, n, bad = 0; double t, one, all, worst = 0, sum = 0; pthread_t th[64]; time_t w; int p[2], q[2]; char c = 1; char *m; size_t sz = 256u << 20;
    mount("proc", "/proc", "proc", 0, 0); mount("sysfs", "/sys", "sysfs", 0, 0); mount("devtmpfs", "/dev", "devtmpfs", 0, 0); i = open("/dev/console", O_RDWR); if (i >= 0) { dup2(i, 0); dup2(i, 1); dup2(i, 2); } setvbuf(stdout, 0, _IOLBF, 0);
    uname(&u); n = sysconf(_SC_NPROCESSORS_ONLN); w = time(0); printf("\nHello from %s %s\n", u.sysname, u.release); line("/proc/cpuinfo", "model name"); printf("  %-12s%d\n", "cores", n); line("/proc/meminfo", "MemTotal"); printf("  %-12s%s", "time (UTC)", asctime(gmtime(&w)));
    t = now(); work(0); one = now() - t; t = now(); for (i = 0; i < n; i++) pthread_create(&th[i], 0, work, (void *)(long)(i + 1)); for (i = 0; i < n; i++) pthread_join(th[i], 0); all = now() - t; printf("  %-12s%.0f ms on one core, %.1f times as much on all\n", "arithmetic", one * 1e3, n * one / all);
    for (i = 0; i < 200; i++) { double a = now(), d; struct timespec s = { 0, 1000000 }; nanosleep(&s, 0); d = now() - a - .001; if (d < 0) bad = 1; if (d > worst) worst = d; sum += d; } printf("  %-12s1 ms sleeps are %.3f ms late, at most %.2f ms\n", "timer", sum / 200 * 1e3, worst * 1e3);
    pipe(p); pipe(q); if (!fork()) { cpu_set_t s; CPU_ZERO(&s); CPU_SET(n > 1, &s); sched_setaffinity(0, sizeof s, &s); while (read(p[0], &c, 1) == 1) write(q[1], &c, 1); _exit(0); } t = now(); for (i = 0; i < 5000; i++) { write(p[1], &c, 1); read(q[0], &c, 1); } printf("  %-12s%.1f us for a question and answer between two programs\n", "switching", (now() - t) / 5000 * 1e6); 
    t = now(); m = mmap(0, sz, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0); if (m != MAP_FAILED) { for (i = 0; i < (int)(sz >> 12); i++) *(int *)(m + ((size_t)i << 12)) = i * 7; printf("  %-12s%.0f ms for 256 MB", "memory", (now() - t) * 1e3); for (i = 0; i < (int)(sz >> 12); i++) if (*(int *)(m + ((size_t)i << 12)) != i * 7) bad = 1; printf("%s\n", bad ? ", DAMAGED" : ", all correct"); munmap(m, sz); }
    { double a = now(); volatile float f[1024]; for (i = 0; i < 1024; i++) f[i] = i; while (now() - a < 1.5) { for (i = 1; i < 1024; i++) f[i] = f[i] * 1.5f / 1.5f; } for (i = 1; i < 1024; i++) if (f[i] < i * .999f || f[i] > i * 1.001f) bad = 1; printf("  %-12s%s\n", "long sums", bad ? "WRONG" : "correct while the rest goes on"); }
    if (!pci()) bad = 1; end(bad ? 1 : 42); return 0;
}
