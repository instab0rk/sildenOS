/* System V's shared memory, semaphores and messages, timers of a process, waiting for several futexes, and processes as files: the same words on Linux and on sildenOS.      gcc -O1 -pthread */
#define _GNU_SOURCE
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <signal.h>
#include <pthread.h>
#include <unistd.h>
#include <errno.h>
#include <poll.h>
#include <time.h>
#include <semaphore.h>
#include <fcntl.h>
#include <sys/signalfd.h>
#include <sys/shm.h>
#include <sys/sem.h>
#include <sys/msg.h>
#include <sys/wait.h>
#include <sys/syscall.h>
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1e3 + t.tv_nsec / 1e6; }
static volatile int ticks, word; static void tick(union sigval v) { ticks += v.sival_int; } static void on(int s, siginfo_t *i, void *u) { if (i->si_code == SI_TIMER) word += i->si_value.sival_int; }
struct waiter { unsigned long long val, at; unsigned fl, rest; }; static volatile unsigned fx[3]; static void *waker(void *a) { usleep(50000); fx[2] = 1; syscall(SYS_futex, &fx[2], 1 | 128, 1); return a; }
int main(void) {
    int id = shmget(IPC_PRIVATE, 10000, IPC_CREAT | 0600), k, st, s, q; char *p = shmat(id, 0, 0), *r; struct shmid_ds d; struct sembuf b = { 0, -1, 0 }, u = { 1, -1, SEM_UNDO }, z = { 0, 0, 0 }, two[2] = { { 0, 1, 0 }, { 0, -2, IPC_NOWAIT } }; struct { long t; char m[20]; } m = { 3, "three" }; double a; unsigned short v[2] = { 0, 5 };
    if (!fork()) { r = shmat(id, 0, 0); strcpy(r + 5000, "from the child"); _exit(0); } wait(0); shmctl(id, IPC_STAT, &d); printf("%s, %d bytes, %d use it\n", p + 5000, (int)d.shm_segsz, (int)d.shm_nattch); shmctl(id, IPC_RMID, 0); p[0] = 1; r = shmat(id, 0, SHM_RDONLY); printf("removed, but still there: %d\n", r != (void *)-1 && r[0] == 1); printf("%d %d ", shmdt(r), shmdt(p)); printf("%d\n", (long)shmat(id, 0, 0) == -1 ? errno : 0);
    printf("%d %d\n", shmget(0x1234567, 100, 0) < 0 ? errno : 0, shmdt((void *)0x5000) ? errno : 0); s = semget(0x7654321, 2, IPC_CREAT | IPC_EXCL | 0600); printf("again: %d\n", semget(0x7654321, 2, IPC_CREAT | IPC_EXCL) < 0 ? errno : 0); semctl(s, 0, SETALL, v);
    if (!fork()) { semop(s, &u, 1); printf("taken: %d\n", semctl(s, 1, GETVAL)); fflush(stdout); usleep(50000); semop(s, &(struct sembuf){ 0, 1, 0 }, 1); _exit(0); } a = now(); semop(s, &b, 1); a = now() - a; wait(0); printf("waited: %d, given back: %d, waiting for 0: %d\n", a > 40, semctl(s, 1, GETVAL), semop(s, &z, 1));
    printf("all or nothing: %d %d\n", semop(s, two, 2) < 0 ? errno : 0, semctl(s, 0, GETVAL)); { struct timespec t = { 0, 30000000 }; a = now(); k = semtimedop(s, &b, 1, &t); a = now() - a; printf("in time: %d %d\n", k < 0 ? errno : 0, a > 25 && a < 400); }
    if (!fork()) { errno = 0; semop(s, &b, 1); _exit(errno); } usleep(50000); semctl(s, 0, IPC_RMID); wait(&st); printf("removed meanwhile: %d\n", WEXITSTATUS(st));
    q = msgget(IPC_PRIVATE, 0600); msgsnd(q, &m, 6, 0); m.t = 1; strcpy(m.m, "one"); msgsnd(q, &m, 4, 0); k = msgrcv(q, &m, 20, -5, 0); printf("%d %ld %s, ", k, m.t, m.m); k = msgrcv(q, &m, 20, 3, 0); printf("%d %ld %s, %d\n", k, m.t, m.m, msgrcv(q, &m, 20, 0, IPC_NOWAIT) < 0 ? errno : 0); if (!fork()) { usleep(30000); m.t = 9; strcpy(m.m, "late"); msgsnd(q, &m, 5, 0); _exit(0); } k = msgrcv(q, &m, 20, 0, 0); printf("%d %s\n", k, m.m); wait(0); msgctl(q, IPC_RMID, 0);
    { timer_t t; struct sigevent e = { 0 }; struct itimerspec i = { { 0, 10000000 }, { 0, 10000000 } }, l; struct sigaction sa = { 0 }; e.sigev_notify = SIGEV_THREAD; e.sigev_notify_function = tick; e.sigev_value.sival_int = 1; printf("timer: %d ", timer_create(CLOCK_MONOTONIC, &e, &t)); timer_settime(t, 0, &i, 0); a = now(); while (ticks < 5 && now() - a < 3000) usleep(1000); timer_gettime(t, &l); printf("%d %d ", ticks >= 5, l.it_interval.tv_nsec == 10000000); timer_delete(t);
      sa.sa_sigaction = on; sa.sa_flags = SA_SIGINFO; sigaction(SIGUSR1, &sa, 0); memset(&e, 0, sizeof e); e.sigev_signo = SIGUSR1; e.sigev_value.sival_int = 7; timer_create(CLOCK_REALTIME, &e, &t); clock_gettime(CLOCK_REALTIME, &i.it_value); i.it_value.tv_sec += i.it_value.tv_nsec >= 950000000; i.it_value.tv_nsec = (i.it_value.tv_nsec + 50000000) % 1000000000; memset(&i.it_interval, 0, 16); a = now(); timer_settime(t, TIMER_ABSTIME, &i, 0); while (!word && now() - a < 3000) usleep(1000); a = now() - a; printf("%d %d\n", word, a > 40 && a < 500); }
    { struct waiter w[3]; pthread_t t; struct timespec e; for (k = 0; k < 3; k++) w[k] = (struct waiter){ 0, (unsigned long)&fx[k], 2 | 128, 0 }; pthread_create(&t, 0, waker, 0); a = now(); k = syscall(449, w, 3, 0, 0, 0); a = now() - a; printf("which one: %d %d, ", k, a > 40); pthread_join(t, 0); k = syscall(449, w, 3, 0, 0, 0); printf("%d, ", k < 0 ? errno : 0); fx[2] = 0; clock_gettime(CLOCK_MONOTONIC, &e); e.tv_nsec += 30000000; if (e.tv_nsec > 999999999) e.tv_sec++, e.tv_nsec -= 1000000000; k = syscall(449, w, 3, 0, &e, CLOCK_MONOTONIC); printf("%d\n", k < 0 ? errno : 0); }
    { int pid = fork(), f; struct pollfd pf; siginfo_t i; if (!pid) { usleep(50000); _exit(9); } f = syscall(434, pid, 0); pf.fd = f; pf.events = POLLIN; printf("%d ", poll(&pf, 1, 0)); printf("%d ", poll(&pf, 1, 2000)); waitid(P_PIDFD, f, &i, WEXITED); printf("%d %d\n", i.si_pid == pid, i.si_status); printf("%d\n", syscall(434, 999999, 0) < 0 ? errno : 0); }
    { sigset_t m; struct signalfd_siginfo i; int f, p; struct pollfd pf; sigemptyset(&m); sigaddset(&m, SIGCHLD); sigaddset(&m, SIGUSR2); sigprocmask(SIG_BLOCK, &m, 0); f = signalfd(-1, &m, SFD_NONBLOCK); pf.fd = f; pf.events = POLLIN; printf("signals as a file: %d ", read(f, &i, sizeof i) < 0 ? errno : 0); if (!(p = fork())) { usleep(50000); _exit(3); } printf("%d ", poll(&pf, 1, 2000)); k = read(f, &i, sizeof i); printf("%d %d ", k, i.ssi_signo == SIGCHLD); wait(0); kill(getpid(), SIGUSR2); k = read(f, &i, sizeof i); printf("%d %d\n", k, i.ssi_signo == SIGUSR2); }
    { sem_t *x = sem_open("/a_name", O_CREAT, 0600, 1); printf("named: %d ", x != SEM_FAILED && !sem_wait(x) && sem_trywait(x) && errno == EAGAIN); printf("%d\n", sem_unlink("/a_name")); } printf("ipc done\n"); return 0;
}
