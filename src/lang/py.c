/* Python in sildenOS, with MicroPython: "run x.py", or "python" for one line after the other. */
#include "lang.h"
#include "py/compile.h"
#include "py/runtime.h"
#include "py/builtin.h"
#include "py/repl.h"
#include "py/gc.h"
#include "py/objstr.h"
#include "py/objfun.h"
#include "py/cstack.h"
#include "py/stackctrl.h"
#include "py/unicode.h"
#include "py/stream.h"
#include "shared/runtime/gchelper.h"
/* what MicroPython asks a system for */
void gc_collect(void) { gc_collect_start(); gc_helper_collect_regs_and_stack(); gc_collect_end(); }
void py_poll(void) { check_break(); }                               /* mpconfigport.h */
void nlr_jump_fail(void *v) { printf("Python: an error outside of everything\n"); asm(".byte 0x0f,0x0b"); for (;;); }
void mp_hal_stdout_tx_strn_cooked(const char *s, size_t n) { con_write(s, (int)n); }
mp_import_stat_t mp_import_stat(const char *p) { int k = exists(p); return k == 1 ? MP_IMPORT_STAT_FILE : k == 2 ? MP_IMPORT_STAT_DIR : MP_IMPORT_STAT_NO_EXIST; }
mp_lexer_t *mp_lexer_new_from_file(qstr name) { size_t n; char *b = read_file(qstr_str(name), &n), *t; if (!b) mp_raise_OSError(2); t = m_new(char, n + 1); memcpy(t, b, n); free(b); return mp_lexer_new_from_str_len(name, t, n, n + 1); }
static mp_obj_t io_open(size_t n, const mp_obj_t *a, mp_map_t *k) { return mp_call_function_n_kw(mp_obj_dict_get(MP_OBJ_FROM_PTR(MP_STATE_VM(mp_module_builtins_override_dict)), MP_OBJ_NEW_QSTR(MP_QSTR_open)), n, 0, a); }      /* the one of lib.py */
MP_DEFINE_CONST_FUN_OBJ_KW(mp_builtin_open_obj, 1, io_open);

/* sys.stdin, sys.stdout and sys.stderr: the terminal */
typedef struct { mp_obj_base_t base; } Tty; static char *typed; static size_t typed_at;
static mp_uint_t tty_read(mp_obj_t o, void *b, mp_uint_t n, int *e) { size_t k; if (!typed) { char *l = read_line(""); typed = lang_alloc(0, strlen(l) + 2); sprintf(typed, "%s\n", l); typed_at = 0; } k = strlen(typed + typed_at); if (k > n) k = n; memcpy(b, typed + typed_at, k); if (!typed[typed_at += k]) lang_alloc(typed, 0), typed = 0; return k; }
static mp_uint_t tty_write(mp_obj_t o, const void *b, mp_uint_t n, int *e) { con_write(b, (int)n); return n; } static mp_uint_t tty_ctl(mp_obj_t o, mp_uint_t what, uintptr_t a, int *e) { return 0; }
static const mp_rom_map_elem_t tty_names[] = { { MP_ROM_QSTR(MP_QSTR_read), MP_ROM_PTR(&mp_stream_read_obj) }, { MP_ROM_QSTR(MP_QSTR_readline), MP_ROM_PTR(&mp_stream_unbuffered_readline_obj) }, { MP_ROM_QSTR(MP_QSTR_readlines), MP_ROM_PTR(&mp_stream_unbuffered_readlines_obj) }, { MP_ROM_QSTR(MP_QSTR_write), MP_ROM_PTR(&mp_stream_write_obj) }, { MP_ROM_QSTR(MP_QSTR_flush), MP_ROM_PTR(&mp_stream_flush_obj) }, { MP_ROM_QSTR(MP_QSTR_close), MP_ROM_PTR(&mp_identity_obj) } };
static MP_DEFINE_CONST_DICT(tty_dict, tty_names); static const mp_stream_p_t tty_p = { .read = tty_read, .write = tty_write, .ioctl = tty_ctl, .is_text = 1 };
static MP_DEFINE_CONST_OBJ_TYPE(tty_type, MP_QSTR_TextIOWrapper, MP_TYPE_FLAG_ITER_IS_STREAM, protocol, &tty_p, locals_dict, &tty_dict);
const Tty mp_sys_stdin_obj = { { &tty_type } }, mp_sys_stdout_obj = { { &tty_type } }, mp_sys_stderr_obj = { { &tty_type } };

/* the module silden */
typedef struct { mp_obj_base_t base; int k; } Fn;
static mp_obj_t make(Val *v) {
    size_t i; if (v->t == V_BOOL) return mp_obj_new_bool(v->n != 0); if (v->t == V_NUM) return v->n == (double)(i64)v->n ? mp_obj_new_int_from_ll((i64)v->n) : mp_obj_new_float(v->n);
    if (v->t == V_STR) return utf8_check((const byte *)v->s, v->len) ? mp_obj_new_str(v->s, v->len) : mp_obj_new_bytes((const byte *)v->s, v->len);
    if (v->t == V_LIST) { mp_obj_t l = mp_obj_new_list(0, 0); for (i = 0; i < v->len; i++) mp_obj_list_append(l, make(&v->l[i])); return l; } return mp_const_none;
}
static void take(Val *v, mp_obj_t o, int k) { if (o == mp_const_none) return; if (mp_obj_is_bool(o)) v->t = V_BOOL, v->n = o == mp_const_true; else if (mp_obj_is_str_or_bytes(o)) v->t = V_STR, v->s = mp_obj_str_get_data(o, &v->len); else if (mp_obj_is_int(o) || mp_obj_is_float(o)) v->t = V_NUM, v->n = mp_obj_get_float(o); else mp_raise_msg_varg(&mp_type_TypeError, MP_ERROR_TEXT("%s(%s): a text, a number, True or False is needed"), lang_api[k].name, lang_api[k].args); }
static int named(const char *args, const char *name) { int i = 0, l = (int)strlen(name); while (*args) { while (*args == ' ' || *args == '[') args++; if (!strncmp(args, name, l) && strchr(",]", args[l])) return i; while (*args && *args != ',') args++; if (*args) args++; i++; } return -1; }
static mp_obj_t fn_call(mp_obj_t self, size_t n, size_t kw, const mp_obj_t *v) {
    Val a[10], r; int k = ((Fn *)MP_OBJ_TO_PTR(self))->k, i, m = (int)n; mp_obj_t o; if (n > 10) mp_raise_TypeError(MP_ERROR_TEXT("too many arguments")); memset(a, 0, sizeof a); memset(&r, 0, sizeof r); for (i = 0; i < (int)n; i++) take(&a[i], v[i], k);
    for (i = 0; i < (int)kw; i++) { const char *w = mp_obj_str_get_str(v[n + 2 * i]); int j = named(lang_api[k].args, w); if (j < 0 || j > 9) mp_raise_msg_varg(&mp_type_TypeError, MP_ERROR_TEXT("%s(%s) has no \"%s\""), lang_api[k].name, lang_api[k].args, w); take(&a[j], v[n + 2 * i + 1], k); if (j >= m) m = j + 1; }
    if (m < lang_need(k)) mp_raise_msg_varg(&mp_type_TypeError, MP_ERROR_TEXT("%s(%s): something is missing"), lang_api[k].name, lang_api[k].args); lang_error[0] = 0; lang_api[k].fn(a, m, &r);
    if (lang_error[0]) { val_free(&r); mp_raise_msg_varg(&mp_type_OSError, MP_ERROR_TEXT("%s"), lang_error); } o = make(&r); if (r.t == V_LIST && lang_api[k].many) { size_t c; mp_obj_t *it; mp_obj_list_get(o, &c, &it); o = mp_obj_new_tuple(c, it); } val_free(&r); return o;
}
static MP_DEFINE_CONST_OBJ_TYPE(fn_type, MP_QSTR_function, MP_TYPE_FLAG_NONE, call, fn_call);

/* running */
static char *out; static size_t outn, outc; static void collect(void *u, const char *s, size_t n) { if (outn + n + 1 > outc) out = lang_alloc(out, outc = (outn + n) * 2 + 400); memcpy(out + outn, s, n); outn += n; out[outn] = 0; }
static int broke(mp_obj_t e, const char *path) {      /* -2: sys.exit() without a number */
    mp_print_t pr; char *p, *q = 0, k[600]; if (mp_obj_exception_match(e, MP_OBJ_FROM_PTR(&mp_type_SystemExit))) { mp_obj_t v = mp_obj_exception_get_value(e); if (v == mp_const_none) return -2; if (mp_obj_is_int(v)) { int c = (int)mp_obj_get_int(v); return c ? c : -2; } mp_obj_print(v, PRINT_STR); printf("\n"); return 1; }
    pr.data = 0; pr.print_strn = collect; out = 0; outn = outc = 0; mp_obj_print_exception(&pr, e); if (!out) return 1; if (path) { snprintf(k, sizeof k, "File \"%.500s\", line ", path); for (p = out; (p = strstr(p, k)); p++) q = p; if (q) { cc_errline = atoi(q + strlen(k)); snprintf(cc_errfile, sizeof cc_errfile, "%s", path); p = out + outn; while (p > out && p[-1] == '\n') *--p = 0; while (p > out && p[-1] != '\n') p--; snprintf(cc_errmsg, sizeof cc_errmsg, "%s", p); } }
    lang_failed(path, out); lang_alloc(out, 0); out = 0; return 1;
}
static int exec(const char *src, const char *name, int how, const char *path) {
    nlr_buf_t nlr; if (!nlr_push(&nlr)) { mp_lexer_t *l = mp_lexer_new_from_str_len(qstr_from_str(name), src, strlen(src), 0); qstr q = l->source_name; mp_parse_tree_t t = mp_parse(l, how); mp_call_function_0(mp_compile(&t, q, how == MP_PARSE_SINGLE_INPUT)); nlr_pop(); return 0; } return broke(MP_OBJ_FROM_PTR(nlr.ret_val), path);
}
static void setup(const char *path, int argc, char **argv) {
    nlr_buf_t nlr; char d[600], *t; int i; if (nlr_push(&nlr)) { broke(MP_OBJ_FROM_PTR(nlr.ret_val), 0); return; }
    { mp_obj_t m = mp_obj_new_module(qstr_from_str("silden")); mp_obj_dict_t *g = mp_obj_module_get_globals(m); for (i = 0; lang_api[i].name; i++) { Fn *f = mp_obj_malloc(Fn, &fn_type); f->k = i; mp_obj_dict_store(MP_OBJ_FROM_PTR(g), MP_OBJ_NEW_QSTR(qstr_from_str(lang_api[i].name)), MP_OBJ_FROM_PTR(f)); } mp_obj_dict_store(MP_OBJ_FROM_PTR(&MP_STATE_VM(mp_loaded_modules_dict)), MP_OBJ_NEW_QSTR(qstr_from_str("silden")), m); }
    snprintf(d, sizeof d, "%s", path ? path : ""); if ((t = strrchr(d, '/'))) *t = 0; else strcpy(d, sys.cwd); mp_sys_path = mp_obj_new_list(0, 0); mp_obj_list_append(mp_sys_path, mp_obj_new_str(d, strlen(d))); snprintf(d, sizeof d, "%.*s", (int)strlen(LANG_SHARED) - 1, LANG_SHARED); mp_obj_list_append(mp_sys_path, mp_obj_new_str(d, strlen(d))); snprintf(d, sizeof d, "/silden/snap/%s/src/lang/python", sys.snapshot); mp_obj_list_append(mp_sys_path, mp_obj_new_str(d, strlen(d)));
    mp_obj_list_init(MP_OBJ_TO_PTR(mp_sys_argv), 0); for (i = 0; i < argc; i++) mp_obj_list_append(mp_sys_argv, mp_obj_new_str(argv[i], strlen(argv[i])));
    if ((t = lang_lib("lib.py"))) { mp_obj_dict_t *g = mp_globals_get(), *l = mp_locals_get(); mp_obj_t n = mp_obj_new_dict(0); mp_globals_set(MP_OBJ_TO_PTR(n)); mp_locals_set(MP_OBJ_TO_PTR(n)); exec(t, "lib.py", MP_PARSE_FILE_INPUT, 0); mp_globals_set(g); mp_locals_set(l); lang_alloc(t, 0); } else printf(T_BAD "lib.py is not there" T_TEXT "\n"); nlr_pop();
}
int py_run(const char *path, const char *src, int argc, char **argv) {
    size_t n = (size_t)128 << 20; char *h; int e = 0, here; if (sys.mem_total && n > sys.mem_total / 8) n = sys.mem_total / 8; while (!(h = lang_alloc(0, n)) && n > 1 << 20) n /= 2; if (!h) { printf("not enough memory\n"); return 1; }
    typed = 0; mp_stack_set_top(&here); mp_stack_set_limit(3 << 20); gc_init(h, h + n); mp_init(); setup(path, argc, argv);
    if (path) e = exec(src, path, MP_PARSE_FILE_INPUT, path);
    else { char *all = 0; printf(T_SUB "MicroPython " MICROPY_VERSION_STRING " in sildenOS. The functions of the system: help(). An empty line or exit leaves." T_TEXT "\n");
        for (;;) { char *l = read_line(all ? T_PC "... " T_TEXT : T_PC ">>> " T_TEXT), *t; if (!all && (!*l || !strcmp(l, "exit") || !strcmp(l, "exit()") || !strcmp(l, "quit()"))) break; t = lang_alloc(all, (all ? strlen(all) : 0) + strlen(l) + 2); if (!all) *t = 0; else strcat(t, "\n"); strcat(t, l); all = t; if (mp_repl_continue_with_input(all)) continue; e = exec(all, "line", MP_PARSE_SINGLE_INPUT, 0); lang_alloc(all, 0); all = 0; if (e == -2) break; } e = 0; }
    mp_deinit(); lang_alloc(h, 0); return e == -2 ? 0 : e;
}
