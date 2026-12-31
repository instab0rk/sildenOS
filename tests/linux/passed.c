/* The end of a connection travels through that connection, and nobody reads it: whoever closes the other end throws it away, and with it the last user of what is just being closed.
   And: a side that has said it will send no more (shutdown) is still there, also when the other side is closed first.
   Chromium does this whenever one of its processes ends early. gcc -O1 passed.c -o passed; it runs on Linux and in sildenOS */
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>
static int give(int s, int what) { char b = 'x', c[CMSG_SPACE(sizeof(int))] = { 0 }; struct iovec v = { &b, 1 }; struct msghdr m = { .msg_iov = &v, .msg_iovlen = 1, .msg_control = c, .msg_controllen = sizeof c };
    struct cmsghdr *h = CMSG_FIRSTHDR(&m); h->cmsg_level = SOL_SOCKET; h->cmsg_type = SCM_RIGHTS; h->cmsg_len = CMSG_LEN(sizeof(int)); memcpy(CMSG_DATA(h), &what, sizeof what); return sendmsg(s, &m, 0) == 1; }
int main(void) {
    int i, k, good = 0; for (i = 0; i < 2000; i++) { int s[2], p[2], q[2]; char b; if (socketpair(AF_UNIX, i & 1 ? SOCK_STREAM : SOCK_SEQPACKET, 0, s) || pipe(p) || socketpair(AF_UNIX, SOCK_STREAM, 0, q)) { perror("socketpair"); return 1; }
        /* s[1] and the end of a pipe go through s[1] itself, several times; one more connection hangs on it */
        for (k = 0; k < 1 + i % 3; k++) if (!give(s[1], s[1]) || !give(s[1], p[1]) || !give(s[1], q[1])) { perror("sendmsg"); return 1; }
        close(s[1]); close(p[1]); close(q[1]); close(s[0]); good += read(p[0], &b, 1) == 0 && read(q[0], &b, 1) == 0; close(p[0]); close(q[0]); }      /* 0: really nobody has the other end any more */
    { int s[64][2], n = 0; char b; for (i = 0; i < 300; i++) { for (k = 0; k < 64; k++) if (socketpair(AF_UNIX, SOCK_STREAM, 0, s[k])) return 1; for (k = 0; k < 64; k += 2) shutdown(s[k][1], SHUT_WR), close(s[k][0]);
        for (k = 1; k < 64; k += 2) n += write(s[k][0], "a", 1) == 1 && read(s[k][1], &b, 1) == 1 && b == 'a'; for (k = 0; k < 64; k++) close(s[k][0]), close(s[k][1]); }
        { int old[64][2], j; for (i = 0; i < 300; i++) { for (k = 0; k < 64; k++) if (socketpair(AF_UNIX, SOCK_STREAM, 0, old[k])) return 1; else shutdown(old[k][1], SHUT_WR), close(old[k][0]); for (k = 0; k < 64; k++) if (socketpair(AF_UNIX, SOCK_STREAM, 0, s[k])) return 1; for (k = 0; k < 64; k++) close(old[k][1]);
            for (j = k = 0; k < 64; k++) j += write(s[k][0], "a", 1) == 1 && write(s[k][1], "b", 1) == 1 && read(s[k][1], &b, 1) == 1 && b == 'a' && read(s[k][0], &b, 1) == 1 && b == 'b'; n += j; for (k = 0; k < 64; k++) close(s[k][0]), close(s[k][1]); } }
        printf("%d of 28800 connections were left alone by the ends of others\n", n); if (n != 28800) return 1; }
    printf("%d of 2000 were closed with everything in them\n", good); return good != 2000; }
