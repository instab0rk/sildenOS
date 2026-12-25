/* Snapshot records on disk; shared by the kernel and the boot manager. */
#include "kernel.h"
#define SNAP "/silden/snap"
int snap_read(const char *name, Snap *s) {
    char p[200], *t, v[80];
    memset(s, 0, sizeof *s); strncpy(s->name, name, 31);
    snprintf(p, sizeof p, SNAP "/%s/meta.txt", name);
    if (!(t = read_file(p, 0))) return 0;
    cfg_get(t, "parent", s->parent, 32); cfg_get(t, "date", s->date, 24); cfg_get(t, "note", s->note, 80); cfg_get(t, "state", s->state, 8);
    s->size = cfg_get(t, "size", v, 80) ? strtoul(v, 0, 10) : 0; s->crc = cfg_get(t, "crc", v, 80) ? strtoul(v, 0, 16) : 0; s->tries = cfg_get(t, "tries", v, 80) ? atoi(v) : 0;
    free(t); return 1;
}
int snap_write(Snap *s) {
    char p[200], b[500]; int n;
    snprintf(p, sizeof p, SNAP "/%s/meta.txt", s->name);
    n = snprintf(b, sizeof b, "parent=%s\ndate=%s\nnote=%s\nsize=%u\ncrc=%08x\nstate=%s\ntries=%d\n", s->parent, s->date, s->note, s->size, s->crc, s->state, s->tries);
    return write_file(p, b, n);
}
static int order(const char *n) { return !strcmp(n, "fresh") ? 0 : !strncmp(n, "update", 6) ? 1 + atoi(n + 6) : 100000; }
static int by_order(const void *a, const void *b) { return order(((Snap *)a)->name) - order(((Snap *)b)->name); }
int snap_list(Snap **out) {
    Entry *e; int n = list_dir(SNAP, &e), i, k = 0; Snap *s;
    if (n < 0) { *out = 0; return 0; }
    s = calloc(n + 1, sizeof *s);
    for (i = 0; i < n; i++) if (e[i].dir && snap_read(e[i].name, &s[k])) k++;
    free(e); qsort(s, k, sizeof *s, by_order); *out = s; return k;
}
int snap_default(char *out) { char *t = read_file("/silden/boot.cfg", 0); int r = t && cfg_get(t, "default", out, 32); free(t); if (!r) out[0] = 0; return r; }
int set_default(const char *n) { char b[80]; return write_file("/silden/boot.cfg", b, snprintf(b, sizeof b, "default=%s\ntimeout=3\n", n)); }

