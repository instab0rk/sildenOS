/* Lua in sildenOS: "run x.lua", or "lua" for one line after the other. */
#include "lang.h"
#include "../vendor/lua/lua.h"
#include "../vendor/lua/lauxlib.h"
#include "../vendor/lua/lualib.h"
static void *mem(void *u, void *p, size_t o, size_t n) { return lang_alloc(p, n); }
static void push(lua_State *L, Val *v) {
    size_t i; if (v->t == V_BOOL) lua_pushboolean(L, v->n != 0); else if (v->t == V_NUM) { if (v->n == (double)(i64)v->n) lua_pushinteger(L, (i64)v->n); else lua_pushnumber(L, v->n); }
    else if (v->t == V_STR) lua_pushlstring(L, v->s, v->len); else if (v->t == V_LIST) { lua_createtable(L, (int)v->len, 0); for (i = 0; i < v->len; i++) push(L, &v->l[i]), lua_rawseti(L, -2, i + 1); } else lua_pushnil(L);
}
static int call(lua_State *L) {
    Val a[10], r; int i, n = lua_gettop(L), k = (int)lua_tointeger(L, lua_upvalueindex(1)); if (n > 10) n = 10; memset(a, 0, sizeof a); memset(&r, 0, sizeof r);
    for (i = 0; i < n; i++) { int t = lua_type(L, i + 1); if (t == LUA_TNUMBER) a[i].t = V_NUM, a[i].n = lua_tonumber(L, i + 1); else if (t == LUA_TBOOLEAN) a[i].t = V_BOOL, a[i].n = lua_toboolean(L, i + 1); else if (t == LUA_TSTRING) a[i].t = V_STR, a[i].s = lua_tolstring(L, i + 1, &a[i].len); else if (t != LUA_TNIL) return luaL_argerror(L, i + 1, "a text, a number, true or false is needed"); }
    if (n < lang_need(k)) return luaL_error(L, "%s(%s): something is missing", lang_api[k].name, lang_api[k].args);
    lang_error[0] = 0; lang_api[k].fn(a, n, &r); if (lang_error[0]) { val_free(&r); return luaL_error(L, "%s", lang_error); }
    if (r.t == V_LIST && lang_api[k].many) { luaL_checkstack(L, (int)r.len, 0); for (i = 0; i < (int)r.len; i++) push(L, &r.l[i]); n = (int)r.len; } else push(L, &r), n = 1; val_free(&r); return n;
}
static void poll(lua_State *L, lua_Debug *d) { check_break(); }
static int trace(lua_State *L) { const char *s = lua_tostring(L, 1); if (!s) { if (luaL_callmeta(L, 1, "__tostring")) return 1; s = lua_pushfstring(L, "(an error of the kind %s)", luaL_typename(L, 1)); } lua_pushstring(L, s); return 1; }
static jmp_buf out_; static int code_; static int do_exit(lua_State *L) { code_ = lua_isboolean(L, 1) ? !lua_toboolean(L, 1) : (int)luaL_optinteger(L, 1, 0); lua_close(L); longjmp(out_, 1); return 0; }      /* also from inside a pcall */
static int result(lua_State *L, int e, const char *path) {      /* what lua_pcall said: the error is on top of the stack */
    const char *s; if (e == LUA_OK) return 0;
    s = lua_tostring(L, -1); if (!s) s = "an error without a text"; lang_failed(path, s); lua_settop(L, 0); return 1;
}
static int say(lua_State *L, int e) { int n; if (e == LUA_OK && (n = lua_gettop(L)) > 0) { lua_getglobal(L, "print"); lua_insert(L, 1); e = lua_pcall(L, n, 0, 0); } e = result(L, e, 0); lua_settop(L, 0); return e; }
static void repl(lua_State *L) {
    char *all = 0; printf(T_SUB "%s in sildenOS. The functions of the system: help(). An empty line or exit leaves." T_TEXT "\n", LUA_RELEASE);
    for (;;) {
        char *l = read_line(all ? T_PC ".. " T_TEXT : T_PC "lua> " T_TEXT), *t; const char *m; int e; if (!all && (!*l || !strcmp(l, "exit"))) return; lua_settop(L, 0);
        if (!all) { lua_pushfstring(L, "return %s", l); if (luaL_loadstring(L, lua_tostring(L, 1)) == LUA_OK) { lua_remove(L, 1); say(L, lua_pcall(L, 0, LUA_MULTRET, 0)); continue; } lua_settop(L, 0); }
        t = lang_alloc(all, (all ? strlen(all) : 0) + strlen(l) + 2); if (!all) *t = 0; else strcat(t, "\n"); strcat(t, l); all = t; e = luaL_loadbuffer(L, all, strlen(all), "=line"); m = e ? lua_tostring(L, -1) : 0;
        if (m && *l && strlen(m) > 5 && !strcmp(m + strlen(m) - 5, "<eof>")) continue; lang_alloc(all, 0); all = 0; say(L, e ? e : lua_pcall(L, 0, LUA_MULTRET, 0));
    }
}
int lua_run(const char *path, const char *src, int argc, char **argv) {
    static const luaL_Reg libs[] = { { "_G", luaopen_base }, { "package", luaopen_package }, { "coroutine", luaopen_coroutine }, { "debug", luaopen_debug }, { "math", luaopen_math }, { "string", luaopen_string }, { "table", luaopen_table }, { "utf8", luaopen_utf8 }, { 0, 0 } };
    lua_State *L = lua_newstate(mem, 0, (unsigned)ticks_us()); const luaL_Reg *l; int i, e; char *t, d[600]; if (!L) { printf("not enough memory\n"); return 1; } if (setjmp(out_)) return code_; lua_sethook(L, poll, LUA_MASKCOUNT, 5000);
    for (l = libs; l->name; l++) luaL_requiref(L, l->name, l->func, 1), lua_pop(L, 1);
    lua_getglobal(L, "package"); lua_getfield(L, -1, "loaded"); lua_newtable(L); for (i = 0; lang_api[i].name; i++) lua_pushinteger(L, i), lua_pushcclosure(L, call, 1), lua_setfield(L, -2, lang_api[i].name); lua_pushvalue(L, -1); lua_setglobal(L, "silden"); lua_setfield(L, -2, "silden"); lua_pop(L, 1);
    snprintf(d, sizeof d, "%s", path ? path : ""); if ((t = strrchr(d, '/'))) *t = 0; else strcpy(d, sys.cwd); lua_pushfstring(L, "%s/?.lua;%s/?/init.lua;" LANG_SHARED "?.lua", d, d); lua_setfield(L, -2, "path"); lua_pushstring(L, ""); lua_setfield(L, -2, "cpath"); lua_settop(L, 0);
    lua_pushcfunction(L, do_exit); lua_setglobal(L, "exit");
    if (!(t = lang_lib("lib.lua")) || luaL_loadbuffer(L, t, strlen(t), "=lib.lua") || lua_pcall(L, 0, 0, 0)) printf(T_BAD "lib.lua: %s" T_TEXT "\n", t ? lua_tostring(L, -1) : "not there"); lang_alloc(t, 0); lua_settop(L, 0);
    lua_newtable(L); for (i = 0; i < argc; i++) lua_pushstring(L, argv[i]), lua_rawseti(L, -2, i); lua_setglobal(L, "arg");
    if (!path) { repl(L); lua_close(L); return 0; }
    lua_pushcfunction(L, trace); lua_pushfstring(L, "@%s", path); if (src[0] == '#') { while (*src && *src != '\n') src++; } e = luaL_loadbufferx(L, src, strlen(src), lua_tostring(L, 2), "t"); lua_remove(L, 2);
    if (!e) { for (i = 1; i < argc; i++) lua_pushstring(L, argv[i]); e = lua_pcall(L, argc > 1 ? argc - 1 : 0, 0, 1); } e = result(L, e, path); lua_close(L); return e;
}
