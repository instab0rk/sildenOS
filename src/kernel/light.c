/* The brightness of a laptop's screen, through the ACPI tables: _BCL lists the steps, _BCM sets one, _BQC says which one it is (ACPI 6.5, appendix B).
 * Many laptops leave that to the graphics driver; there is nothing to set then, and "brightness" says so. Nothing is asked before somebody wants to see it. */
#include "kernel.h"
#include <lai/core.h>
int acpi_ready(void); int acpi_call(lai_nsnode_t *dev, const char *name, lai_variable_t *out); extern uint64_t lai_deadline; uint64_t laihost_timer(void);
static lai_nsnode_t *dev; static int looked, level = -1, nstep, step[64], to;
static int look(void *a) {
    struct lai_ns_iterator it = LAI_NS_ITERATOR_INITIALIZER; lai_nsnode_t *n; lai_variable_t v = LAI_VAR_INITIALIZER, e = LAI_VAR_INITIALIZER; int i, j, k; u64 x;
    while (!dev && (n = lai_ns_iterate(&it))) if (lai_ns_get_node_type(n) == LAI_NODETYPE_DEVICE && lai_resolve_path(n, "_BCL") && lai_resolve_path(n, "_BCM")) dev = n;
    if (!dev || !acpi_call(dev, "_BCL", &v) || v.type != LAI_PACKAGE) { dev = 0; return 0; }
    k = lai_exec_pkg_size(&v); for (i = 2; i < k && nstep < 64; i++) { if (lai_obj_get_pkg(&v, i, &e) || lai_obj_get_integer(&e, &x) || x > 100) continue; for (j = 0; j < nstep && step[j] != (int)x; j++); if (j < nstep) continue; for (j = nstep++; j && step[j - 1] > (int)x; j--) step[j] = step[j - 1]; step[j] = (int)x; }      /* the first two are repeated: what suits the mains and the battery */
    lai_var_finalize(&e); lai_var_finalize(&v); if (nstep < 2) { dev = 0; return 0; } memset(&v, 0, sizeof v); if (lai_resolve_path(dev, "_BQC") && acpi_call(dev, "_BQC", &v) && !lai_obj_get_integer(&v, &x) && x <= 100) level = (int)x; lai_var_finalize(&v); if (level < 0) level = step[nstep - 1]; return 1;
}
static int put_(void *a) {
    LAI_CLEANUP_STATE lai_state_t s; lai_variable_t r = LAI_VAR_INITIALIZER, v = LAI_VAR_INITIALIZER; int bad; lai_init_state(&s); v.type = LAI_INTEGER; v.integer = to; lai_deadline = laihost_timer() + 10000000; bad = lai_eval_args(&r, lai_resolve_path(dev, "_BCM"), &s, 1, &v); lai_var_finalize(&r); return !bad;
}
/* in percent; -1: this PC has no way for it that SildenOS knows */
int light_get(void) { if (!looked) { looked = 1; if (acpi_ready()) { if (guarded(look, 0, "brightness") != 1) dev = 0; lai_deadline = 0; } klog(dev ? "brightness: %d steps, now %d%%\n" : "brightness: no _BCM\n", nstep, level); } return dev ? level : -1; }
int light_set(int p) {
    int i, b = 0, ok; if (light_get() < 0 || !acpi_ready()) return 0; for (i = 1; i < nstep; i++) if (abs(step[i] - p) < abs(step[b] - p)) b = i; if (step[b] == level && p != level) { if (p > level && b < nstep - 1) b++; else if (p < level && b) b--; }      /* the steps may be larger than what was asked for */
    if (step[b] < 1 && nstep > 1) b = 1; to = step[b]; ok = guarded(put_, 0, "brightness") == 1; lai_deadline = 0; if (ok) level = to; return ok;
}
int c_brightness(int c, char **v) {
    int p = light_get(); if (p < 0) { printf("The firmware of this PC has no way to set the brightness that SildenOS knows.\n"); return 1; }
    if (c > 1) { int n = atoi(v[1]); if (v[1][0] == '+' || v[1][0] == '-') n += p; if (n < 1) n = 1; if (n > 100) n = 100; if (!light_set(n)) { printf(T_BAD "The firmware did not take it." T_TEXT "\n"); return 1; } } printf("The screen is at %d%%. " T_SUB "brightness 60, brightness +10, brightness -10" T_TEXT "\n", light_get()); return 0;
}
