/* JavaScript in sildenOS, with the engine that also runs web pages: "run x.js", or "javascript" for one line after the other. */
#include "lang.h"
#include "../vendor/js/quickjs.h"
long long js_wall_ms(void);
static JSValue jsil, jhook; static const char *jpath, *jdir;
static void *jc(void *o, size_t c, size_t n) { void *p = lang_alloc(0, c * n); if (p) memset(p, 0, c * n); return p; } static void *jm(void *o, size_t n) { return lang_alloc(0, n); } static void jf(void *o, void *p) { lang_alloc(p, 0); } static void *jr(void *o, void *p, size_t n) { return lang_alloc(p, n); } static size_t js(const void *p) { return lang_size((void *)p); }
static int64_t wall(void *o) { return js_wall_ms() * 1000000; }      /* nanoseconds, all of them */
 static int64_t mono(void *o) { return (int64_t)ticks_us() * 1000; } static int zone(void *o, int64_t ms) { return 0; }
static JSValue make(JSContext *c, Val *v) {
    if (v->t == V_BOOL) return JS_NewBool(c, v->n != 0); if (v->t == V_NUM) return JS_NewNumber(c, v->n); if (v->t == V_STR) return JS_NewStringLen(c, v->s, v->len);
    if (v->t == V_LIST) { JSValue a = JS_NewArray(c); size_t i; for (i = 0; i < v->len; i++) JS_SetPropertyUint32(c, a, (uint32_t)i, make(c, &v->l[i])); return a; } return JS_NULL;
}
static JSValue call(JSContext *c, JSValueConst self, int n, JSValueConst *v, int k) {
    Val a[10], r; JSValue o; int i; if (n > 10) n = 10; memset(a, 0, sizeof a); memset(&r, 0, sizeof r); if (n < lang_need(k)) return JS_ThrowTypeError(c, "%s(%s): something is missing", lang_api[k].name, lang_api[k].args);
    for (i = 0; i < n; i++) if (JS_IsNumber(v[i])) a[i].t = V_NUM, JS_ToFloat64(c, &a[i].n, v[i]); else if (JS_IsBool(v[i])) a[i].t = V_BOOL, a[i].n = JS_ToBool(c, v[i]); else if (!JS_IsNull(v[i]) && !JS_IsUndefined(v[i])) { if (!(a[i].s = JS_ToCStringLen(c, &a[i].len, v[i]))) goto out; a[i].t = V_STR; }
    lang_error[0] = 0; lang_api[k].fn(a, n, &r);
out: for (i = 0; i < n; i++) if (a[i].t == V_STR) JS_FreeCString(c, a[i].s); if (JS_HasException(c)) { val_free(&r); return JS_EXCEPTION; } if (lang_error[0]) { val_free(&r); return JS_ThrowPlainError(c, "%s", lang_error); } o = make(c, &r); val_free(&r); return o;
}
static int jexit, jcode; static JSValue quit(JSContext *c, JSValueConst self, int n, JSValueConst *v) { jexit = 1; jcode = 0; if (n) JS_ToInt32(c, &jcode, v[0]); JS_ThrowInternalError(c, "exit"); { JSValue e = JS_GetException(c); JS_SetUncatchableError(c, e); return JS_Throw(c, e); } }

static int poll(JSRuntime *rt, void *o) { check_break(); return 0; }

/* ---- import ---- */
static int fill_mod(JSContext *c, JSModuleDef *m) { int i; for (i = 0; lang_api[i].name; i++) JS_SetModuleExport(c, m, lang_api[i].name, JS_GetPropertyStr(c, jsil, lang_api[i].name)); JS_SetModuleExport(c, m, "default", JS_DupValue(c, jsil)); return 0; }
static char *norm(JSContext *c, const char *base, const char *name, void *o) {      /* "silden", "./x.js" next to the file, or one of /home/programs/lib */
    char p[600], q[640]; const char *e = strrchr(base, '/'); if (!strcmp(name, "silden")) return js_strdup(c, name); if (*name == '/') strcpy(p, ""); else if (*name == '.') snprintf(p, sizeof p, "%.*s/", e ? (int)(e - base) : 0, base); else strcpy(p, LANG_SHARED); snprintf(q, sizeof q, "%s%.300s", p, name);
    abs_path(p, q); if (exists(p) != 1) { strcpy(q, p); strcat(p, ".js"); if (exists(p) != 1) { char d[400]; snprintf(d, sizeof d, "%.*s/%.200s", e ? (int)(e - base) : 0, base, name); abs_path(p, d); if (exists(p) != 1) strcat(p, ".js"); if (exists(p) != 1) strcpy(p, q); } } return js_strdup(c, p);
}
static JSModuleDef *load(JSContext *c, const char *name, void *o) {
    JSModuleDef *m; JSValue f; char *b, *t; size_t n; int i; if (!strcmp(name, "silden")) { if (!(m = JS_NewCModule(c, name, fill_mod))) return 0; for (i = 0; lang_api[i].name; i++) JS_AddModuleExport(c, m, lang_api[i].name); JS_AddModuleExport(c, m, "default"); return m; }
    if (exists(name) != 1 || !(b = read_file(name, &n))) { JS_ThrowReferenceError(c, "%s: there is no such module", name); return 0; } i = (int)strlen(name); t = lang_alloc(0, n + 40); n = i > 5 && !strcmp(name + i - 5, ".json") ? sprintf(t, "export default ") : 0; strcpy(t + n, b); free(b); f = JS_Eval(c, t, strlen(t), name, JS_EVAL_TYPE_MODULE | JS_EVAL_FLAG_COMPILE_ONLY); lang_alloc(t, 0); if (JS_IsException(f)) return 0; m = JS_VALUE_GET_PTR(f); JS_FreeValue(c, f); return m;
}

/* ---- running ---- */
static void broke(JSContext *c, JSValue e) {      /* the error, and where it was */
    JSValue st = JS_GetPropertyStr(c, e, "stack"); const char *s, *t = JS_IsString(st) ? JS_ToCString(c, st) : 0; char *b; if (JS_HasException(c)) JS_FreeValue(c, JS_GetException(c)); if (jexit) { JS_FreeValue(c, st); JS_FreeCString(c, t); JS_FreeValue(c, e); return; }
    s = JS_ToCString(c, e); if (!s) JS_FreeValue(c, JS_GetException(c)); snprintf(cc_errmsg, sizeof cc_errmsg, "%.200s", s ? s : "an error"); b = lang_alloc(0, (s ? strlen(s) : 20) + (t ? strlen(t) : 0) + 4); sprintf(b, "%s\n%s", s ? s : "an error", t ? t : ""); lang_failed(jpath, b); lang_alloc(b, 0); JS_FreeCString(c, s); JS_FreeCString(c, t); JS_FreeValue(c, st); JS_FreeValue(c, e);
}
static JSValue lastbad; static int bad; static void reject(JSContext *c, JSValueConst p, JSValueConst why, bool handled, void *o) { if (!handled) { if (bad) JS_FreeValue(c, lastbad); lastbad = JS_DupValue(c, why); bad = 1; } else if (bad) JS_FreeValue(c, lastbad), bad = 0; }
static int drain(JSContext *c, int all) {      /* promises and timers; 1: an error */
    JSContext *x; JSValue r; double w; for (;;) {
        for (;;) { int k = JS_ExecutePendingJob(JS_GetRuntime(c), &x); if (k < 0) { broke(x, JS_GetException(x)); return 1; } if (!k) break; } if (bad) { bad = 0; broke(c, lastbad); return 1; } if (jexit) return 0;
        r = JS_Call(c, jhook, JS_UNDEFINED, 0, 0); if (JS_IsException(r)) { broke(c, JS_GetException(c)); return 1; } w = -1; JS_ToFloat64(c, &w, r); JS_FreeValue(c, r); if (w < 0) { if (!JS_IsJobPending(JS_GetRuntime(c))) return 0; } else if (!all && w > 0) return 0; else if (w > 0) sleep_ms(w > 20 ? 20 : (int)w + 1);
    }
}
static int run(JSContext *c, const char *src, const char *name, int show) {
    int mod = !show && JS_DetectModule(src, strlen(src)); JSValue r = JS_Eval(c, src, strlen(src), name, mod ? JS_EVAL_TYPE_MODULE : JS_EVAL_TYPE_GLOBAL); if (JS_IsException(r)) { broke(c, JS_GetException(c)); return 1; }
    if (show && !JS_IsUndefined(r)) { JSValue g = JS_GetGlobalObject(c), k = JS_GetPropertyStr(c, g, "console"), f = JS_GetPropertyStr(c, k, "show"), o = JS_Call(c, f, k, 1, &r); JS_FreeValue(c, o); JS_FreeValue(c, f); JS_FreeValue(c, k); JS_FreeValue(c, g); } JS_FreeValue(c, r); return drain(c, !show);
}
int jscript_run(const char *path, const char *src, int argc, char **argv) {
    static const JSMallocFunctions mf = { jc, jm, jf, jr, js }; JSRuntimeOptions ro; JSRuntime *rt; JSContext *c; JSValue g, a, f, h; int i, e = 0; char *t; if (path && !strcmp(path, "")) path = 0; bad = jexit = jcode = 0; jpath = path;
    memset(&ro, 0, sizeof ro); ro.version = JS_RUNTIME_OPTIONS_VERSION; ro.malloc_functions = &mf; ro.timezone_offset = zone; ro.realtime_clock = wall; ro.monotonic_clock = mono; if (!(rt = JS_NewRuntime3(&ro))) return 1; JS_SetMaxStackSize(rt, 3 << 20); JS_SetGCThreshold(rt, 16 << 20); JS_SetInterruptHandler(rt, poll, 0); c = JS_NewContext(rt); JS_SetModuleLoaderFunc(rt, norm, load, 0); JS_SetHostPromiseRejectionTracker(rt, reject, 0);
    g = JS_GetGlobalObject(c); jsil = JS_NewObject(c); for (i = 0; lang_api[i].name; i++) JS_SetPropertyStr(c, jsil, lang_api[i].name, JS_NewCFunctionMagic(c, call, lang_api[i].name, lang_need(i), JS_CFUNC_generic_magic, i)); JS_SetPropertyStr(c, g, "silden", JS_DupValue(c, jsil)); JS_SetPropertyStr(c, g, "exit", JS_NewCFunction(c, quit, "exit", 1));
    a = JS_NewArray(c); for (i = 0; i < argc; i++) JS_SetPropertyUint32(c, a, i, JS_NewString(c, argv[i])); JS_SetPropertyStr(c, g, "args", a);
    jhook = JS_UNDEFINED; if (!(t = lang_lib("lib.js"))) printf(T_BAD "lib.js is not there" T_TEXT "\n"), e = 1; else { f = JS_Eval(c, t, strlen(t), "lib.js", JS_EVAL_TYPE_GLOBAL); if (JS_IsException(f)) broke(c, JS_GetException(c)), e = 1; else { h = JS_Call(c, f, JS_UNDEFINED, 1, &jsil); if (JS_IsException(h)) broke(c, JS_GetException(c)), e = 1; else jhook = h; JS_FreeValue(c, f); } lang_alloc(t, 0); }
    if (e) ; else if (path) { char *q = 0; if (src[0] == '#') { q = lang_alloc(0, strlen(src) + 3); sprintf(q, "//%s", src); } e = run(c, q ? q : src, path, 0); lang_alloc(q, 0); }
    else { char *all = 0; printf(T_SUB "JavaScript in sildenOS. The functions of the system: help(). An empty line or exit leaves." T_TEXT "\n");
        while (!jexit) { char *l = read_line(all ? T_PC ".. " T_TEXT : T_PC "js> " T_TEXT); if (!all && (!*l || !strcmp(l, "exit"))) break; t = lang_alloc(all, (all ? strlen(all) : 0) + strlen(l) + 2); if (!all) *t = 0; else strcat(t, "\n"); strcat(t, l); all = t; if (*l && !lang_whole(all)) continue; run(c, all, "line", 1); lang_alloc(all, 0); all = 0; } }
    if (bad) JS_FreeValue(c, lastbad); bad = 0; JS_FreeValue(c, jhook); JS_FreeValue(c, jsil); JS_FreeValue(c, g); JS_FreeContext(c); JS_FreeRuntime(rt); return jexit ? jcode : e;
}
