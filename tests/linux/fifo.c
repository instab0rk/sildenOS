/* pipes with names (mkfifo): the same words on Linux and on sildenOS, in the folder given */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>
#include <poll.h>
#include <signal.h>
#include <sys/stat.h>
#include <sys/wait.h>
static int P(int f, int e) { struct pollfd p = { f, e, 0 }; poll(&p, 1, 0); return p.revents; } static void on(int s) { }
int main(int c, char **v) {
    int r, w, k; char b[50]; struct stat s; struct sigaction a = { 0 }; chdir(v[1]); unlink("a pipe"); printf("%d ", mkfifo("a pipe", 0600)); printf("%d ", mkfifo("a pipe", 0600) ? errno : 0); stat("a pipe", &s); printf("%o\n", s.st_mode); signal(SIGPIPE, SIG_IGN);
    w = open("a pipe", O_WRONLY | O_NONBLOCK); printf("nobody reads: %d\n", w < 0 ? errno : 0); r = open("a pipe", O_RDONLY | O_NONBLOCK); printf("%d %d\n", P(r, POLLIN), (int)read(r, b, 9)); w = open("a pipe", O_WRONLY | O_NONBLOCK); k = write(w, "hello", 5); printf("%d %d %d\n", k, P(r, POLLIN), (int)read(r, b, 9)); printf("%d\n", read(r, b, 9) < 0 ? errno : 0); close(w); printf("gone: %d %d\n", P(r, POLLIN), (int)read(r, b, 9)); close(r);
    if (!fork()) { usleep(50000); w = open("a pipe", O_WRONLY); write(w, "waited", 7); _exit(0); } r = open("a pipe", O_RDONLY); k = read(r, b, 50); printf("%d %s\n", k, b); wait(0); close(r); r = open("a pipe", O_RDWR); k = write(r, "both", 5); printf("%d ", k); k = read(r, b, 50); printf("%d %s\n", k, b); close(r);
    a.sa_handler = on; sigaction(SIGALRM, &a, 0); ualarm(30000, 0); r = open("a pipe", O_RDONLY); printf("broken off: %d\n", r < 0 ? errno : 0); r = open("a pipe", O_RDONLY | O_NONBLOCK); printf("%d ", r); unlink("a pipe"); printf("%d %d\n", stat("a pipe", &s) ? errno : 0, (int)read(r, b, 9)); return 0;
}
