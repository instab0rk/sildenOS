/* The first program of the Linux that gets the NVIDIA card (linux/kernel-nvidia with linux/gpu.img). It puts three things on top of each other and goes on in there: Steam's Linux as it is
 * (only read), what "steam install nvidia" has fetched from NVIDIA (on Steam's own disk, only read here), and memory for all changes. So Steam's Linux itself stays the same with and without a card. */
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
static void bad(const char *s) { printf("@failed %s (%s)\n", s, strerror(errno)); fflush(stdout); sleep(1); int h = open("/dev/port", O_WRONLY); if (h >= 0) pwrite(h, "\1", 1, 0x5D0); for (;;) pause(); }
static void copy(const char *n) { char a[200], b[200], t[65536]; int h, o, k; struct stat s; snprintf(a, 200, "/gpu/%s", n); snprintf(b, 200, "/new/silden/gpu/%s", n); if ((h = open(a, O_RDONLY)) < 0) return; fstat(h, &s); if ((o = open(b, O_WRONLY | O_CREAT | O_TRUNC, s.st_mode & 0777)) < 0) bad("no memory for the card's files"); while ((k = read(h, t, sizeof t)) > 0) if (write(o, t, k) != k) bad("no memory for the card's files"); close(h); close(o); unlink(a); }
static void run(char *const *v) { int p = fork(), s; if (!p) { if (chroot("/low") || chdir("/")) _exit(1); int h = open("/dev/null", O_RDWR); dup2(h, 1); dup2(h, 2); execv(v[0], v); _exit(1); } if (p > 0) waitpid(p, &s, 0); }
int main(void) {
    static const char *const f[] = { "init", "guard", "install", "pretend", "load", "end", "sum", "version", "nvidia.ko", "nvidia-uvm.ko", "nvidia-modeset.ko", "nvidia-drm.ko" }; int i; char low[300]; struct stat s; static char *fsck[] = { "/usr/sbin/e2fsck", "-p", "/dev/vdb", 0 };
    mount("devtmpfs", "/dev", "devtmpfs", 0, 0); for (i = 0; i < 3; i++) { int h = open("/dev/ttyS0", O_RDWR); if (h >= 0 && h != i) dup2(h, i), h > 2 && close(h); } setvbuf(stdout, 0, _IONBF, 0);
    mkdir("/low", 0755); mkdir("/data", 0755); mkdir("/mem", 0755); mkdir("/new", 0755);
    for (i = 0; i < 50 && stat("/dev/vda", &s); i++) usleep(100000); if (mount("/dev/vda", "/low", "squashfs", MS_RDONLY, 0)) bad("Steam's Linux cannot be read");
    if (!stat("/dev/vdb", &s)) { mount("/dev", "/low/dev", 0, MS_BIND, 0); run(fsck); umount("/low/dev"); mount("/dev/vdb", "/data", "ext4", MS_NOATIME, "commit=15"); }      /* a new disk has no file system yet: Steam's init makes it */
    snprintf(low, sizeof low, "/data/.nvidia/%s/tree", VERSION); i = !stat("/data/.nvidia/" VERSION "/complete", &s);
    if (mount("mem", "/mem", "tmpfs", 0, "mode=755") || mkdir("/mem/new", 0755) || mkdir("/mem/work", 0755)) bad("no memory");
    { char o[500]; snprintf(o, sizeof o, "lowerdir=%s%s/low,upperdir=/mem/new,workdir=/mem/work", i ? low : "", i ? ":" : ""); if (mount("sildenOS", "/new", "overlay", 0, o)) bad("the layers do not fit together"); }
    mkdir("/new/silden/gpu", 0755); for (i = 0; i < (int)(sizeof f / sizeof *f); i++) copy(f[i]); if (mount("/dev", "/new/dev", 0, MS_MOVE, 0)) bad("no devices");
    if (chdir("/new") || mount(".", "/", 0, MS_MOVE, 0) || chroot(".") || chdir("/")) bad("the change to Steam's Linux"); execl("/silden/gpu/init", "init", (char *)0); bad("/silden/gpu/init"); return 1;
}
