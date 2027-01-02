/* silden-portal: answers, on the message bus that Discord has for itself, what Discord asks when it wants to show a screen: org.freedesktop.portal.ScreenCast, as far as Chromium uses it. Which screen it is, and whether at all,
 * is asked by sildenOS itself (src/kernel/cast.c, by /dev/share); this only carries the question and the answer. The picture comes by the other half, pipewire.c.
 *     silden-portal [the file that stands for /dev/share]       DBUS_SESSION_BUS_ADDRESS says where the bus is */
#include <dbus/dbus.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#define CAST "org.freedesktop.portal.ScreenCast"
static DBusConnection *bus; static const char *dev = "/dev/share";
static struct { char path[300], who[100], ask[300]; int waits, on, w, h; } se;          /* one session at a time. ask: the request that waits for an answer */
static void dev_say(const char *s) { int f = open(dev, O_WRONLY); if (f >= 0) { if (write(f, s, strlen(s)) < 0) perror("share"); close(f); } }
static void dev_read(char *o, int n) { int f = open(dev, O_RDONLY), k = f < 0 ? -1 : (int)read(f, o, n - 1); if (f >= 0) close(f); o[k > 0 ? k : 0] = 0; }
static void send_(DBusMessage *m) { if (m) { dbus_connection_send(bus, m, 0); dbus_message_unref(m); } dbus_connection_flush(bus); }
/* ---- a{sv} ---- */
static void var(DBusMessageIter *d, const char *key, const char *sig, int type, const void *v) { DBusMessageIter e, x; dbus_message_iter_open_container(d, DBUS_TYPE_DICT_ENTRY, 0, &e); dbus_message_iter_append_basic(&e, DBUS_TYPE_STRING, &key); dbus_message_iter_open_container(&e, DBUS_TYPE_VARIANT, sig, &x); dbus_message_iter_append_basic(&x, type, v); dbus_message_iter_close_container(&e, &x); dbus_message_iter_close_container(d, &e); }
static void opt(DBusMessageIter *i, const char *want, char *o, int n) {      /* a word from the options that i stands at */
    DBusMessageIter d, e, v; *o = 0; if (dbus_message_iter_get_arg_type(i) != DBUS_TYPE_ARRAY) return; for (dbus_message_iter_recurse(i, &d); dbus_message_iter_get_arg_type(&d) == DBUS_TYPE_DICT_ENTRY; dbus_message_iter_next(&d)) { const char *k = "", *s; dbus_message_iter_recurse(&d, &e); dbus_message_iter_get_basic(&e, &k); dbus_message_iter_next(&e); dbus_message_iter_recurse(&e, &v); if (!strcmp(k, want) && dbus_message_iter_get_arg_type(&v) == DBUS_TYPE_STRING) dbus_message_iter_get_basic(&v, &s), snprintf(o, n, "%s", s); } }
static int plain(const char *s) { if (!*s) return 0; for (; *s; s++) if (!strchr("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_", *s)) return 0; return 1; }
static void name_of(char *o, int n, const char *kind, const char *who, const char *token) { int i; snprintf(o, n, "/org/freedesktop/portal/desktop/%s/%s/%s", kind, *who == ':' ? who + 1 : who, token); for (i = 0; o[i]; i++) if (o[i] == '.') o[i] = '_'; }
/* ---- the answer to a request: a signal from its path ---- */
static void answer(const char *path, const char *who, unsigned code, int what) {          /* what: 1 the session's name, 2 the picture */
    DBusMessage *m = dbus_message_new_signal(path, "org.freedesktop.portal.Request", "Response"); DBusMessageIter i, d; if (!m) return; dbus_message_set_destination(m, who); dbus_message_iter_init_append(m, &i); dbus_message_iter_append_basic(&i, DBUS_TYPE_UINT32, &code); dbus_message_iter_open_container(&i, DBUS_TYPE_ARRAY, "{sv}", &d);
    if (what == 1) { const char *s = se.path; var(&d, "session_handle", "s", DBUS_TYPE_STRING, &s); }
    if (what == 2) {      /* streams: a(ua{sv}) */
        DBusMessageIter e, v, a, s, p, e2, v2, z; const char *k = "streams", *q = "size"; dbus_uint32_t node = 1, kind = 1; dbus_int32_t w = se.w, h = se.h; dbus_message_iter_open_container(&d, DBUS_TYPE_DICT_ENTRY, 0, &e); dbus_message_iter_append_basic(&e, DBUS_TYPE_STRING, &k); dbus_message_iter_open_container(&e, DBUS_TYPE_VARIANT, "a(ua{sv})", &v); dbus_message_iter_open_container(&v, DBUS_TYPE_ARRAY, "(ua{sv})", &a); dbus_message_iter_open_container(&a, DBUS_TYPE_STRUCT, 0, &s); dbus_message_iter_append_basic(&s, DBUS_TYPE_UINT32, &node); dbus_message_iter_open_container(&s, DBUS_TYPE_ARRAY, "{sv}", &p);
        var(&p, "source_type", "u", DBUS_TYPE_UINT32, &kind); dbus_message_iter_open_container(&p, DBUS_TYPE_DICT_ENTRY, 0, &e2); dbus_message_iter_append_basic(&e2, DBUS_TYPE_STRING, &q); dbus_message_iter_open_container(&e2, DBUS_TYPE_VARIANT, "(ii)", &v2); dbus_message_iter_open_container(&v2, DBUS_TYPE_STRUCT, 0, &z); dbus_message_iter_append_basic(&z, DBUS_TYPE_INT32, &w); dbus_message_iter_append_basic(&z, DBUS_TYPE_INT32, &h); dbus_message_iter_close_container(&v2, &z); dbus_message_iter_close_container(&e2, &v2); dbus_message_iter_close_container(&p, &e2);
        dbus_message_iter_close_container(&s, &p); dbus_message_iter_close_container(&a, &s); dbus_message_iter_close_container(&v, &a); dbus_message_iter_close_container(&e, &v); dbus_message_iter_close_container(&d, &e); }
    dbus_message_iter_close_container(&i, &d); send_(m);
}
static void over(int say) { if (!*se.path) return; if (se.on || se.waits) dev_say("stop"); if (say) { DBusMessage *m = dbus_message_new_signal(se.path, "org.freedesktop.portal.Session", "Closed"); DBusMessageIter i, d; if (m) { dbus_message_set_destination(m, se.who); dbus_message_iter_init_append(m, &i); dbus_message_iter_open_container(&i, DBUS_TYPE_ARRAY, "{sv}", &d); dbus_message_iter_close_container(&i, &d); send_(m); } } memset(&se, 0, sizeof se); }
static void refuse(DBusMessage *m, const char *why) { send_(dbus_message_new_error(m, "org.freedesktop.portal.Error.Failed", why)); }
static const struct { const char *n; dbus_uint32_t v; } props[] = { { "AvailableSourceTypes", 1 }, { "AvailableCursorModes", 2 }, { "version", 4 } };      /* whole screens, with the arrow in them */
static int properties(DBusMessage *m) {
    DBusMessageIter i, v, d; DBusMessage *r; const char *of = "", *n = ""; int k; if (!dbus_message_iter_init(m, &i) || dbus_message_iter_get_arg_type(&i) != DBUS_TYPE_STRING) return 0; dbus_message_iter_get_basic(&i, &of); if (strcmp(of, CAST)) return 0;
    if (dbus_message_is_method_call(m, DBUS_INTERFACE_PROPERTIES, "GetAll")) { r = dbus_message_new_method_return(m); dbus_message_iter_init_append(r, &i); dbus_message_iter_open_container(&i, DBUS_TYPE_ARRAY, "{sv}", &d); for (k = 0; k < 3; k++) var(&d, props[k].n, "u", DBUS_TYPE_UINT32, &props[k].v); dbus_message_iter_close_container(&i, &d); send_(r); return 1; }
    if (!dbus_message_is_method_call(m, DBUS_INTERFACE_PROPERTIES, "Get") || !dbus_message_iter_next(&i) || dbus_message_iter_get_arg_type(&i) != DBUS_TYPE_STRING) return 0; dbus_message_iter_get_basic(&i, &n); for (k = 0; k < 3; k++) if (!strcmp(n, props[k].n)) { r = dbus_message_new_method_return(m); dbus_message_iter_init_append(r, &i); dbus_message_iter_open_container(&i, DBUS_TYPE_VARIANT, "u", &v); dbus_message_iter_append_basic(&v, DBUS_TYPE_UINT32, &props[k].v); dbus_message_iter_close_container(&i, &v); send_(r); return 1; } return 0;
}
static DBusHandlerResult got(DBusConnection *c, DBusMessage *m, void *x) {
    const char *who = dbus_message_get_sender(m), *n = dbus_message_get_member(m), *of = ""; DBusMessageIter i; char token[120], req[300]; DBusMessage *r; const char *p = req;
    if (dbus_message_is_signal(m, DBUS_INTERFACE_DBUS, "NameOwnerChanged")) { const char *a, *b, *d; if (dbus_message_get_args(m, 0, DBUS_TYPE_STRING, &a, DBUS_TYPE_STRING, &b, DBUS_TYPE_STRING, &d, DBUS_TYPE_INVALID) && !*d && *se.who && !strcmp(a, se.who)) over(0); return DBUS_HANDLER_RESULT_NOT_YET_HANDLED; }      /* who asked is gone */
    if (dbus_message_is_signal(m, DBUS_INTERFACE_LOCAL, "Disconnected")) { over(0); exit(0); }
    if (dbus_message_get_type(m) != DBUS_MESSAGE_TYPE_METHOD_CALL) return DBUS_HANDLER_RESULT_NOT_YET_HANDLED; if (dbus_message_has_interface(m, DBUS_INTERFACE_PROPERTIES)) return properties(m) ? DBUS_HANDLER_RESULT_HANDLED : DBUS_HANDLER_RESULT_NOT_YET_HANDLED;
    if (dbus_message_is_method_call(m, "org.freedesktop.portal.Session", "Close")) { if (strcmp(dbus_message_get_path(m), se.path) || strcmp(who, se.who)) { refuse(m, "no such session"); return DBUS_HANDLER_RESULT_HANDLED; } send_(dbus_message_new_method_return(m)); over(0); return DBUS_HANDLER_RESULT_HANDLED; }
    if (dbus_message_is_method_call(m, "org.freedesktop.portal.Request", "Close")) { send_(dbus_message_new_method_return(m)); if (se.waits && !strcmp(dbus_message_get_path(m), se.ask)) over(0); return DBUS_HANDLER_RESULT_HANDLED; }
    if (!dbus_message_has_interface(m, CAST) || !dbus_message_iter_init(m, &i)) return DBUS_HANDLER_RESULT_NOT_YET_HANDLED;
    if (!strcmp(n, "CreateSession")) {
        char s[120]; opt(&i, "handle_token", token, sizeof token); opt(&i, "session_handle_token", s, sizeof s); if (!plain(token) || !plain(s)) { refuse(m, "no name for it"); return DBUS_HANDLER_RESULT_HANDLED; }
        over(1); snprintf(se.who, sizeof se.who, "%s", who); name_of(se.path, sizeof se.path, "session", who, s); name_of(req, sizeof req, "request", who, token); r = dbus_message_new_method_return(m); dbus_message_append_args(r, DBUS_TYPE_OBJECT_PATH, &p, DBUS_TYPE_INVALID); send_(r); answer(req, who, 0, 1); return DBUS_HANDLER_RESULT_HANDLED; }
    if (dbus_message_iter_get_arg_type(&i) == DBUS_TYPE_OBJECT_PATH) dbus_message_iter_get_basic(&i, &of); if (!*se.path || strcmp(of, se.path) || strcmp(who, se.who)) { refuse(m, "no such session"); return DBUS_HANDLER_RESULT_HANDLED; } dbus_message_iter_next(&i);
    if (!strcmp(n, "OpenPipeWireRemote")) { int f; if (!se.on) { refuse(m, "no screen was chosen"); return DBUS_HANDLER_RESULT_HANDLED; } f = open(dev, O_RDONLY); r = dbus_message_new_method_return(m); if (f < 0 || !dbus_message_append_args(r, DBUS_TYPE_UNIX_FD, &f, DBUS_TYPE_INVALID)) { dbus_message_unref(r); refuse(m, "the screen cannot be opened"); } else send_(r); if (f >= 0) close(f); return DBUS_HANDLER_RESULT_HANDLED; }
    if (!strcmp(n, "Start")) dbus_message_iter_next(&i); else if (strcmp(n, "SelectSources")) return DBUS_HANDLER_RESULT_NOT_YET_HANDLED;
    opt(&i, "handle_token", token, sizeof token); if (!plain(token)) { refuse(m, "no name for it"); return DBUS_HANDLER_RESULT_HANDLED; } name_of(req, sizeof req, "request", who, token); r = dbus_message_new_method_return(m); dbus_message_append_args(r, DBUS_TYPE_OBJECT_PATH, &p, DBUS_TYPE_INVALID); send_(r);
    if (*n == 'S' && n[1] == 'e') answer(req, who, 0, 0); else { snprintf(se.ask, sizeof se.ask, "%s", req); se.waits = 1; se.on = 0; dev_say("ask"); puts("Discord asks for a screen"); fflush(stdout); }
    return DBUS_HANDLER_RESULT_HANDLED;
}
int main(int c, char **v) {
    DBusError e; struct pollfd p; int fd = -1; if (c > 1) dev = v[1]; signal(SIGPIPE, SIG_IGN); dbus_error_init(&e); if (!(bus = dbus_bus_get(DBUS_BUS_SESSION, &e))) { printf("no bus: %s\n", e.message); return 1; } dbus_connection_set_exit_on_disconnect(bus, 0);
    dbus_bus_add_match(bus, "type='signal',sender='org.freedesktop.DBus',member='NameOwnerChanged'", 0); dbus_connection_add_filter(bus, got, 0, 0); if (dbus_bus_request_name(bus, "org.freedesktop.portal.Desktop", DBUS_NAME_FLAG_DO_NOT_QUEUE, &e) != DBUS_REQUEST_NAME_REPLY_PRIMARY_OWNER) { printf("the name is taken\n"); return 1; } dbus_connection_get_unix_fd(bus, &fd);
    for (;;) {
        char b[80]; while (dbus_connection_dispatch(bus) == DBUS_DISPATCH_DATA_REMAINS); dbus_connection_flush(bus);
        if (se.waits || se.on) { dev_read(b, sizeof b);
            if (se.waits && strncmp(b, "ask", 3)) { se.waits = 0; if (sscanf(b, "yes %d %d", &se.w, &se.h) == 2) { se.on = 1; answer(se.ask, se.who, 0, 2); } else answer(se.ask, se.who, 1, 0); }
            else if (se.on && strncmp(b, "yes", 3)) { se.on = 0; over(1); } }
        p.fd = fd; p.events = POLLIN; p.revents = 0; poll(&p, 1, se.waits ? 100 : se.on ? 400 : -1); if (!dbus_connection_read_write(bus, 0)) { over(0); return 0; }
    }
}
