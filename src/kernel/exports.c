/* Functions that live code may call. Add a line here (and to silden.h) to offer more. */
#include "silden.h"
void __chkstk(void);
unsigned long long __fixunsdfdi(double); double __floatundidf(unsigned long long); float __floatundisf(unsigned long long); unsigned long long __fixunssfdi(float); 
#define X(f) { #f, (void *)f },
const struct { const char *name; void *fn; } exports[] = {
    X(memcpy) X(memmove) X(memset) X(memcmp) X(memchr) X(strlen) X(strcpy) X(strncpy) X(strcat) X(strcmp) X(strncmp) X(stricmp) X(strnicmp) X(strchr) X(strrchr) X(strstr) X(strdup) X(strlwr)
    X(isdigit) X(isalpha) X(isalnum) X(isspace) X(isupper) X(islower) X(isxdigit) X(isprint) X(toupper) X(tolower)
    X(malloc) X(calloc) X(realloc) X(free) X(atoi) X(abs) X(strtol) X(strtoul) X(strtoll) X(strtoull) X(strtod) X(qsort) X(rand) X(srand) X(exit)
    X(ldexp) X(fabs) X(floor) X(sqrt) X(sin) X(cos) X(setjmp) X(longjmp)
    X(putchar) X(puts) X(printf) X(sprintf) X(snprintf) X(vsnprintf)
    X(os) X(put) X(text) X(fill) X(box) X(flush) X(redraw) X(blit) X(rect) X(hotspot) X(cursor_shown) X(getkey) X(interrupted) X(sleep_ms) X(ticks_ms) X(now)
    X(read_file) X(write_file) X(remove_path) X(make_dir) X(exists) X(copy_path) X(list_dir) X(add_command) X(add_tab) X(run_command)
    X(set_theme) X(theme_count) X(theme_name) X(theme_rgb) X(set_resolution) X(set_status) X(notify) X(mem_used) X(cpu_usage) X(cpu_history) X(battery) X(temperature) X(go_tab) X(open_in_editor)
    X(cores) X(parallel) X(spawn) X(task_done) X(task_join) X(task_stop) X(on_main) X(clipboard) X(set_clipboard)
    X(read_line) X(open_path) X(audio_beep) X(fgetc) X(fgets) X(ungetc) X(feof) X(ferror) X(getenv) X(iscntrl) X(isgraph) X(ispunct)
    X(http_fetch) X(http_free) X(url_join) X(net_up) X(net_status) X(fw_status) X(net_error) X(dns_lookup) X(tcp_open) X(tcp_send) X(tcp_recv) X(tcp_close)
    X(__chkstk) X(alloca) X(__fixunsdfdi) X(__floatundidf) X(__floatundisf) X(__fixunssfdi)
    { 0, 0 } };
