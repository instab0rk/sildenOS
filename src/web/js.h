/* JavaScript on pages: the engine is QuickJS-ng in src/vendor/js, js.c connects it to the page, dom.js has what browsers offer to scripts.
 * Like the rest of src/web this knows nothing about the network or the screen: whoever shows the page fills in jshost and
 * calls js_step() again and again, always from the same place (in SildenOS: one fiber per page, see page.c). */
#ifndef WEB_JS_H
#define WEB_JS_H
typedef struct { Node *n; char *url, *text; int len; u8 kind, mode, state, asked; } Script;      /* kind: 0 classic, 1 module. mode: 0 in its place, 1 after the page, 2 whenever it comes. state: 0 to be fetched, 1 there, 2 failed, 3 done */
typedef struct {
    void (*yield)(void);                                             /* a script has been at it for a while: let the others have a turn */
    int (*stop)(Page *p);                                            /* give up? */
    void (*http)(Page *p, int id, const char *method, const char *url, const char *head, const char *body, int n, int flags);      /* answer with js_http(). flags: 1 with cookies, 2 no redirects, 4 only ones to the same site */
    char *(*load)(Page *p, const char *url, int *n);                 /* waits for it; malloc'ed. For modules */
    void (*hint)(Page *p, const char *url);                          /* that will be needed soon */
    void (*navigate)(Page *p, const char *url, int how);             /* 0 a new page, 1 instead of this one, 2 again, 3 back or forward by atoi(url), 4 only the address changes (new entry), 5 the same without a new entry; 6 and 7 like 4 and 5, and go to the place behind the # */
    void (*log)(int level, const char *s);
    void (*view)(Page *p, float *o); void (*scroll)(Page *p, float x, float y);      /* o: sx, sy in CSS pixels */
    char *(*cookie)(Page *p, const char *set); char *(*store)(Page *p, const char *set);      /* set 0: read (malloc'ed) */
    void (*focus)(Page *p, Node *n); void (*submit)(Page *p, Node *form, Node *by); void (*press)(Page *p, Node *n);
    double (*ms)(void), (*wall)(void); int (*zone)(long long ms); void (*rnd)(void *b, int n); char *(*source)(int *n);      /* source: dom.js */
} JsHost;
extern JsHost jshost;
int js_open(Page *p); void js_close(Page *p);
int js_step(Page *p, int loaded);                                    /* does the next thing; 0: nothing to do now. loaded: all pictures and files are there */
Script *js_next(Page *p);                                            /* a script that has to be fetched, or 0 */
void js_script(Page *p, const char *url, const char *text, int n);    /* here it is; url: the very pointer from js_next(); text 0: it failed */
void js_http(Page *p, int id, int status, const char *head, const char *body, int n, const char *url);      /* status 0: no answer */
int js_event(Page *p, const char *type, Node *n, const char *init);  /* init: JSON. 1: the page does not want the usual thing to happen */
int js_wants(Page *p, const char *type); double js_wait(Page *p);    /* does anybody listen? how long until something is due, ms */
void js_sync(Page *p); const char *js_error(Page *p);                /* a layout, if scripts changed something */
int js_run(Page *p, const char *code, char *out, int n);             /* for "js" in the terminal and for tests */
int js_busy(Page *p); int js_images(Page *p, Image *im, Node **l, int max);      /* the <img>s that show this picture, also the ones that are not in the page yet */
#endif
