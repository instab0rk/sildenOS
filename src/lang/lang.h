/* What Python, JavaScript and Lua have in common in sildenOS: the functions of the module "silden" (api.c), and memory that is given back even when a
 * program is stopped in the middle. */
#ifndef LANG_H
#define LANG_H
#include "../kernel/kernel.h"
enum { V_NIL, V_BOOL, V_NUM, V_STR, V_LIST };
typedef struct Val { int t; double n; const char *s; size_t len; char *own; struct Val *l; } Val;      /* a list has len values; own: memory that belongs to it */
typedef struct { const char *name, *args, *help; void (*fn)(Val *a, int n, Val *r); int many; } Api;      /* many: the answer is always so many things (size: columns and rows), which Lua gives as that many values */
extern const Api lang_api[]; extern char lang_error[200];          /* what went wrong, or "": it becomes an error of the language */
int lang_find(const char *name, size_t len); void val_free(Val *v); int lang_stop(void); void check_break(void);      /* lang_stop: Ctrl+C was pressed. check_break: ends the program then; every engine calls it now and then, because it is only safe between two steps */
void *lang_alloc(void *p, size_t n); size_t lang_size(void *p); void *lang_level(void), lang_end(void *level);      /* n 0: free. lang_end: everything since lang_level */
int lang_need(int k);                                               /* how many of its arguments have to be there */
#define LANG_SHARED "/home/programs/lib/"                        /* modules for every program */
char *lang_lib(const char *name);                                   /* src/lang/<name>, in lang_alloc's memory */
void lang_failed(const char *path, const char *text);               /* writes the error; "file:12: text" in it is where the editor goes */
int lang_whole(const char *s);                                      /* 0: a bracket or a text is still open */
int lang_snprintf(char *b, size_t n, const char *f, ...); int lang_num(char *b, size_t n, const char *spec, double d);      /* printf with exact fractions */
int py_run(const char *path, const char *src, int argc, char **argv), lua_run(const char *path, const char *src, int argc, char **argv), jscript_run(const char *path, const char *src, int argc, char **argv);
int lang_of(const char *path), lang_run(const char *path, const char *src, int argc, char **argv); extern const char *const lang_ends[], *const lang_names[]; void lang_init(void);
#endif
