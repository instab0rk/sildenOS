/* The tables in which src/kernel/lxfs.c finds names: files and folders are made, renamed, opened and removed by chance, and after each step everything that the long lists have must be found through the tables, and nothing else.
 * What every step answers is printed, so that two versions of lxfs.c can be compared.    tests/host/names_test.sh [first seed] [how many] */
#ifndef LXFS
#define LXFS "../../src/kernel/lxfs.c"
#endif
#include LXFS
u64 h_arena(u64 n); int printf(const char *, ...); int atoi(const char *); extern int *nobreak; static int nb_;
static u32 rnd_; static int R(int n) { rnd_ = rnd_ * 1103515245 + 12345; return (int)((rnd_ >> 16) % n); }
static const char *const nm[] = { "a", "B", "c.txt", "Deep", "e", "F1" };
static void name(char *o) { int d = R(4) + 1, i; strcpy(o, R(3) ? "/home/.games/t" : "/tmp/t"); for (i = 0; i < d; i++) { strcat(o, "/"); strcat(o, nm[R(6)]); } }
static void sane(int step) {
#ifndef OLD_CODE
    MemEnt *m; Node *n; int a = 0, b = 0, i; for (m = mem; m; m = m->next) { a++; if (!mem_at(m->path) || strcmp(mem_at(m->path)->path, m->path)) { printf("step %d: %s is not found in memory\n", step, m->path); exit(1); } }
    for (i = 0; i < NHASH; i++) for (m = mem_h[i]; m; m = m->hn) b++; if (a != b) { printf("step %d: %d in the list, %d in the table\n", step, a, b); exit(1); } a = b = 0;
    for (n = nodes; n; n = n->next) if (n->kind == N_HOME && n->path && !n->gone) { a++; if (open_home(n->path) != n) { printf("step %d: %s is not found\n", step, n->path); exit(1); } } for (i = 0; i < NHASH; i++) for (n = node_h[i]; n; n = n->hn) b++; if (a != b) { printf("step %d: %d open, %d in the table\n", step, a, b); for (n = nodes; n; n = n->next) if (n->kind == N_HOME) printf("  open %p %s gone %d kept %d refs %d\n", n, n->path, n->gone, (int)n->kept, n->refs); for (i = 0; i < NHASH; i++) for (n = node_h[i]; n; n = n->hn) printf("  table %d %p %s gone %d\n", i, n, n->path, n->gone); exit(1); }
#endif
}
/* large files of programs on their way to the disk: written from the beginning to the end, here and there, made shorter; what arrives has to be the same, in whatever pieces it went */
static u32 big_(const char *base) {
    static u8 b[1 << 20]; int r; for (r = 0; r < 12; r++) { u32 z = (2u << 20) + R(32767) * 300u, at, i; u8 *m = malloc(z), *d; char p[200]; File *f; size_t got = 0; for (i = 0; i < z; i++) m[i] = (u8)(i * 7 + (i >> 11) + r); lx_mkdir("/home/.games/t"); strcpy(p, r & 1 ? "/home/big" : "/home/.games/t/big");      /* through the queue, and straight */ if (lx_open(p, 0x242, 0644, &f)) { printf("FAILED: big file cannot be made\n"); return 1; }
        for (at = 0; at < z; ) { u32 n = R(3) ? 1 << 20 : 1 + R(32767) * 8; if (n > z - at) n = z - at; node_write(f->node, at, m + at, n); at += n; if (!R(5) && at > 200000) { u32 o = (u32)R(32767) * 6 % (at - 100000), k; for (k = 0; k < 90000; k++) m[o + k] ^= 0x55; node_write(f->node, o, m + o, 90000); } if (!R(6)) lx_disk(0); } if (!R(3)) { z -= 100000; lx_size(f->node, z); } lx_sync(f->node); lx_close(f); lx_disk(1);
        { char real[400]; snprintf(real, sizeof real, "%s", p); d = (u8 *)read_file(real, &got); if (!d || got != z || memcmp(d, m, z)) { printf("FAILED: big file %d: %llu bytes, not %u\n", r, (u64)got, z); return 1; } free(d); } free(m); lx_unlink(p, 0); lx_disk(1); } printf("  ok   %d large files\n", r); return 0; }
int main(int c, char **v) {
    static File *op[12]; int s, i, k, steps = 4000; char p[300], q[300]; extern const char *names_base; extern void names_time(void); names_base = v[1]; names_time(); rnd_ = atoi(v[2]); nobreak = &nb_; h_arena(1ULL << 30); sys.mem_total = 8ULL << 30; lx_wall0 = 1700000000000LL; tsc_at = rdtsc_(); for (i = 0; memroot[i]; i++) lx_mkdir(memroot[i]); lx_mkdir("/tmp/t"); lx_mkdir("/home/.games/t");
    if (c > 3 && !strcmp(v[3], "big")) return big_(v[1]);
    if (c > 3) {      /* how long a name takes, with as many files as Steam and a day's work leave behind */
        static const char *const way[] = { "/home/.games/steam", "/home/.games/steam/.local", "/home/.games/steam/.local/share", "/home/.games/steam/.local/share/Steam", "/home/.games/steam/.local/share/Steam/package" }; Loc l; File *f; u64 a; lx_fifo("/home/.games/pipe", 0644); for (i = 0; i < 5; i++) lx_mkdir(way[i]);
        for (i = 0; i < 3600; i++) { snprintf(p, 300, "/tmp/t/a-file-with-number-%d", i); if (!lx_open(p, 0x42, 0644, &f)) lx_close(f); } for (i = 0; i < 390; i++) { snprintf(p, 300, "%s/part-%d", way[4], i); if (!lx_open(p, 0x42, 0644, &f)) lx_close(f); } lx_disk(1);
        { Loc m; int bad; lx_mkdir("/home/.games/one"); lx_disk(1); bad = lx_find(&l, "/home/.games/one", 1) || lx_find(&m, "/home/.games/one/.", 1) || l.no != m.no || lx_find(&m, "/home/.games/./one/././", 1) || l.no != m.no || lx_find(&m, way[4], 1) || m.no == l.no || (!lx_find(&m, "/home/.games/missing/.", 1) && m.type);      /* "folder/." is the folder: cp -r folder/. other */
          if (bad) { printf("FAILED: a folder with /. behind it is another one\n"); return 1; } }
        snprintf(p, 300, "%s/no-such-name", way[4]); a = ticks_us(); for (i = 0; i < 2000; i++) lx_find(&l, p, 1); printf("a name that is not there, 7 deep: %d ns\n", (int)((ticks_us() - a) / 2)); return 0; }
    for (s = 0; s < steps; s++) { i64 r = 0; name(p); name(q); k = R(16); i = R(12);
        if (k < 4) { if (op[i]) lx_close(op[i]); op[i] = 0; r = lx_open(p, R(2) ? 0x42 : R(2) ? 0x242 : 0, 0644, &op[i]); if (r) op[i] = 0; } else if (k < 6) { if (op[i]) lx_close(op[i]); op[i] = 0; }
        else if (k < 8) { if (op[i] && op[i]->node) r = node_write(op[i]->node, R(9000), "some words", 10); } else if (k < 10) r = lx_mkdir(p); else if (k < 12) r = lx_unlink(p, R(3) == 0); else if (k < 14) r = lx_rename(p, q, 0); else if (k == 14) { Loc l; r = lx_find(&l, p, 1); if (!r) r = l.type * 1000000 + (l.type == 2 ? l.size : 0); } else if (R(3)) lx_disk(1); else r = lx_fifo(p, 0644);
        printf("%d %d %s %s %d\n", s, k, p, q, (int)r); sane(s); }
    for (i = 0; i < 12; i++) if (op[i]) lx_close(op[i]); lx_disk(1); lxfs_end(); sane(-1); return 0;
}
