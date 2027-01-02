/* Snapshots: /system/snap/<name> holds a kernel and the complete source it was built from. */
#include "kernel.h"
#define SNAP "/system/snap"
extern int *nobreak;

/* compare /src with the source stored in the running snapshot. Returns bit 1: live files differ, bit 2: kernel files differ */
void breathe(void);                                              /* ask.c: the others get a turn, when this is done in the background */
static int cmp_dir(const char *a, const char *b, const char *rel, int print) {
    Entry *x, *y; int n = list_dir(a, &x), m = list_dir(b, &y), i, j, r = 0; char p[500], q[500], z[300]; u8 *seen;
    if (n < 0) n = 0, x = 0; if (m < 0) m = 0, y = 0;
    seen = calloc(m + 1, 1);
    for (i = 0; i < n; i++) {
        const char *what = 0; int k; breathe();
        k = strlen(x[i].name); if (k && x[i].name[k - 1] == '~') continue;
        for (j = 0; j < m && stricmp(x[i].name, y[j].name); j++);
        snprintf(p, sizeof p, "%s/%s", a, x[i].name); snprintf(q, sizeof q, "%s/%s", b, x[i].name); snprintf(z, sizeof z, "%s/%s", rel, x[i].name);
        if (j < m) seen[j] = 1;
        if (x[i].dir) { r |= cmp_dir(p, q, z, print); continue; }
        if (j == m) what = "new    ";
        else if (x[i].size != y[j].size) what = "changed";
        else { size_t l1, l2; char *f = read_file(p, &l1), *g = read_file(q, &l2); if (!f || !g || l1 != l2 || memcmp(f, g, l1)) what = "changed"; free(f); free(g); }
        if (what) { if (print) printf(T_GW "  %s" T_TEXT "  %s\n", what, z + 1); r |= strncmp(z, "/live/", 6) && strncmp(z, "/config/", 8) ? 2 : 1; }
    }
    for (j = 0; j < m; j++) if (!seen[j]) { snprintf(z, sizeof z, "%s/%s", rel, y[j].name); if (print) printf(T_BAD "  removed" T_TEXT "  %s\n", z + 1); r |= strncmp(z, "/live/", 6) && strncmp(z, "/config/", 8) ? 2 : 1; }
    free(seen); free(x); free(y); return r;
}
int src_away(void);                                             /* home.c */
int src_diff(int print) {
    char p[200]; int r;
    if (sys.readonly || src_away()) return 0;
    snprintf(p, sizeof p, SNAP "/%s/src", sys.snapshot);
    r = cmp_dir("/src", p, "", print); sys.dirty = r; return r;
}

/* is /src what this snapshot has? */
int src_is(const char *name) { char p[200]; snprintf(p, sizeof p, SNAP "/%s/src", name); return exists(p) == 2 && !cmp_dir("/src", p, "", 0); }

/* all of it: the kernel on FAT, and the source wherever that is (home.c) */
void home_snap_gone(const char *d), home_sync(void); int snap_is_old(const char *name), src_for_old(const char *from);
static int gone(const char *d) { int ok = remove_path(d); home_snap_gone(d); return ok; }
/* store /src plus a kernel image as a new snapshot; meta.txt is written last and makes it valid */
int snap_create(const char *name, const char *note, const char *kernel, int fresh) {
    char d[200], p[260]; Snap s; size_t n; char *k; Clock c = now();
    snprintf(d, sizeof d, SNAP "/%s", name);
    gone(d);
    if (!(k = read_file(kernel, &n)) || !make_dir(d)) { free(k); return 0; }
    snprintf(p, sizeof p, "%s/kernel.efi", d);
    if (!write_file(p, k, n)) { free(k); gone(d); return 0; }
    snprintf(p, sizeof p, "%s/src", d);
    if (!copy_tree("/src", p, 1)) { free(k); gone(d); return 0; }
    memset(&s, 0, sizeof s); strncpy(s.name, name, 31); strncpy(s.parent, sys.snapshot, 31); strncpy(s.note, note, 79);
    snprintf(s.date, 24, "%04d-%02d-%02d %02d:%02d", c.year, c.month, c.day, c.hour, c.min);
    s.size = (u32)n; s.crc = crc32(0, k, n); strcpy(s.state, "new"); free(k); home_sync();      /* the source is on the disk before meta.txt says that it is */
    return snap_write(&s);
}
int snap_update(const char *note) {
    Snap *l; int n, i, max = 0, d; char name[32], k[200]; int ok;
    if (sys.readonly) { printf(T_BAD "This is a read-only disc. Install to a disk or write the ISO to a USB stick first." T_TEXT "\n"); return 0; }
    if (src_away()) { printf(T_BAD "The source is on STDfs, which is not open." T_TEXT " " T_HI "stdfs on" T_TEXT " opens it.\n"); return 0; }
    d = src_diff(1);
    if (!d) { printf("Nothing has changed in /src since " T_HI "%s" T_TEXT ".\n", sys.snapshot); return 0; }
    if ((d & 1) && cc_load_all("/src/live", 1)) { printf(T_BAD "A live file does not work, so no snapshot was made." T_TEXT " Type " T_HI "fix" T_TEXT " to open it.\n"); return 0; }
    n = snap_list(&l); for (i = 0; i < n; i++) if (!strncmp(l[i].name, "update", 6) && atoi(l[i].name + 6) > max) max = atoi(l[i].name + 6);
    free(l); snprintf(name, sizeof name, "update%d", max + 1);
    if (sys.disk_free < 24 << 20) { printf(T_BAD "Less than 24 MB free. Delete an old snapshot first: snap delete <name>" T_TEXT "\n"); return 0; }
    snprintf(k, sizeof k, SNAP "/%s/kernel.efi", sys.snapshot);
    if (d & 2) {
        printf("Rebuilding the kernel from /src ...\n");
        if (!cc_kernel("/src", "/system/kernel.new")) { printf(T_BAD "Build failed. Nothing was changed; %s keeps running." T_TEXT "\n", sys.snapshot); if (cc_errline) printf("Type " T_HI "fix" T_TEXT " to open the editor at the error.\n"); return 0; }
        strcpy(k, "/system/kernel.new");
    }
    printf("Saving snapshot " T_HI "%s" T_TEXT " ...\n", name);
    (*nobreak)++; ok = snap_create(name, *note ? note : d & 2 ? "kernel change" : "live change", k, 0) && set_default(name); (*nobreak)--;
    remove_path("/system/kernel.new");
    if (!ok) { printf(T_BAD "Could not write the snapshot (disk full?)" T_TEXT "\n"); return 0; }
    if (!(d & 2)) {                                       /* same kernel, live files already running: just continue as the new snapshot */
        Snap s; strcpy(sys.snapshot, name); if (snap_read(name, &s)) { strcpy(s.state, "good"); snap_write(&s); }
        printf(T_OK "Now running %s." T_TEXT "\n", name);
    } else printf(T_OK "%s is ready." T_TEXT " Type " T_HI "reboot" T_TEXT " to start it. If it fails to start, the boot manager returns to %s.\n", name, sys.snapshot);
    sys.dirty = 0; fs_stat();
    return 1;
}
int snap_rollback(const char *name) {
    Snap s; char p[200]; int ok;
    if (sys.readonly) { printf(T_BAD "Read-only disc: there is nothing to roll back." T_TEXT "\n"); return 0; }
    if (!snap_read(name, &s)) { printf(T_BAD "No snapshot called %s" T_TEXT " (see: snap)\n", name); return 0; }
    snprintf(p, sizeof p, SNAP "/%s/src", name);
    if (src_away() && exists(p) != 2) {                      /* the kernel is on FAT: that is enough to start it */
        strcpy(s.state, "good"); s.tries = 0; ok = snap_write(&s) && set_default(name); if (ok) printf(T_OK "%s starts next." T_TEXT " /src stays as it is, because STDfs is not open.\n", name); else printf(T_BAD "Rollback did not finish: disk error" T_TEXT "\n"); return ok;
    }
    (*nobreak)++;
    if (src_diff(0)) { remove_path("/home/before-rollback"); make_dir("/home"); copy_tree("/src", "/home/before-rollback", 1); printf("Your unsaved changes in /src were kept in " T_HI "/home/before-rollback" T_TEXT "\n"); }
    snprintf(p, sizeof p, SNAP "/%s/src", name);
    if (exists(p) != 2) { (*nobreak)--; printf(T_BAD "%s has no source tree" T_TEXT "\n", name); return 0; }
    remove_path("/src"); ok = copy_tree(p, "/src", 1); if (snap_is_old(name)) ok = src_for_old(p) && ok; home_sync();      /* from before the source went to STDfs: it looks for it on FAT */
    strcpy(s.state, "good"); s.tries = 0; ok = snap_write(&s) && set_default(name) && ok;
    (*nobreak)--;
    if (ok) printf(T_OK "Rolled back to %s." T_TEXT " Type " T_HI "reboot" T_TEXT " to start it.\n", name); else printf(T_BAD "Rollback did not finish: disk error" T_TEXT "\n");
    return ok;
}
int snap_delete(const char *name) {
    char p[200], d[32]; Snap s;
    if (!strcmp(name, sys.snapshot)) { printf(T_BAD "%s is running right now" T_TEXT "\n", name); return 0; }
    if (!strcmp(name, "fresh")) { printf(T_BAD "fresh is the safety net and cannot be deleted" T_TEXT "\n"); return 0; }
    if (snap_default(d) && !strcmp(d, name)) { printf(T_BAD "%s is the default for the next start; pick another with rollback first" T_TEXT "\n", name); return 0; }
    if (!snap_read(name, &s)) { printf(T_BAD "No snapshot called %s" T_TEXT "\n", name); return 0; }
    snprintf(p, sizeof p, SNAP "/%s", name); (*nobreak)++; gone(p); (*nobreak)--; fs_stat();
    printf("Deleted %s\n", name); return 1;
}
/* first key press: display and keyboard work, so this snapshot is good */
void snap_confirm(void) {
    Snap s; sys.confirmed = 1;
    if (sys.readonly || sys.safemode || !snap_read(sys.snapshot, &s) || (!strcmp(s.state, "good") && !s.tries)) return;
    strcpy(s.state, "good"); s.tries = 0; snap_write(&s);
}

/* ---- SNAPSHOTS tab ---- */
static Snap *sl; static int sn, sel, stale = 1; extern int prompt_again;
void snap_refresh(void) { stale = 1; }
void snap_draw(Rect v) {
    int i, y; char d[32]; static u64 t;
    if (stale || ticks_ms() - t > 5000) { free(sl); sn = snap_list(&sl); stale = 0; t = ticks_ms(); }
    snap_default(d); fill(v, ' ', C_TEXT, C_BACK);
    if (sel >= sn) sel = sn - 1; if (sel < 0) sel = 0;
    text(v.x + 1, v.y + 1, C_SUB, C_BACK, "  %-10s %-17s %-10s %-7s %9s  %s", "SNAPSHOT", "CREATED", "FROM", "STATE", "KERNEL", "NOTE");
    for (i = 0; i < sn && i < v.h - 8; i++) {
        Snap *s = &sl[i]; int bad = !strcmp(s->state, "bad"), run = !strcmp(s->name, sys.snapshot), f = bad ? C_BAD : run ? C_PC : C_TEXT, b = i == sel ? C_INPUT : C_BACK;
        y = v.y + 3 + i; fill(rect(v.x + 1, y, v.w - 2, 1), ' ', f, b);
        text(v.x + 1, y, f, b, "%s %-10s %-17s %-10s %-7s %6u KB  %.*s", i == sel ? ">" : " ", s->name, s->date, s->parent, s->state, s->size / 1024, v.w > 110 ? v.w - 80 : 20, s->note);
        if (run || !strcmp(d, s->name)) text(v.x + v.w - 24, y, f, b, "%s%s", run ? "[running]" : "         ", !strcmp(d, s->name) ? "[next boot]" : "");
    }
    y = v.y + v.h - 4;
    text(v.x + 2, y, C_TEXT, C_BACK, T_HI "Enter" T_TEXT " roll back to selected    " T_HI "U" T_TEXT " save /src as next snapshot    " T_HI "Del" T_TEXT " delete    " T_HI "R" T_TEXT " reboot");
    text(v.x + 2, y + 1, sys.dirty ? C_GW : C_SUB, C_BACK, sys.readonly ? "Running from a read-only disc." : sys.dirty ? "/src has changes that are not in a snapshot yet." : "/src matches the running snapshot.");
}
int snap_key(Key k) {
    char c[80];
    if (k.key == K_UP) { sel--; return 1; } if (k.key == K_DOWN) { sel++; return 1; }
    if (k.key == K_CLICK || k.key == K_DCLICK) { int i = sys.my - (sys.view.y + 3); if (i >= 0 && i < sn && i < sys.view.h - 8) sel = i; return 1; }   /* select only: rolling back stays on Enter */
    if (k.key == K_WHEELUP || k.key == K_WHEELDOWN) { { int n = (sys.lines + 2) / 3; sel += k.key == K_WHEELUP ? -n : n; } return 1; }
    if (!sn) return 0;
    if (k.ch == '\n') snprintf(c, 80, "rollback %s", sl[sel < sn ? sel : 0].name);
    else if (k.ch == 'u' || k.ch == 'U') strcpy(c, "build"); else if (k.ch == 'r' || k.ch == 'R') strcpy(c, "reboot");
    else if (k.key == K_DEL) snprintf(c, 80, "snap delete %s", sl[sel].name); else return 0;
    go_tab("TERMINAL"); redraw(); printf("\n" T_SUB "> %s" T_TEXT "\n", c); run_command(c); stale = 1; prompt_again = 1; return 1;
}
