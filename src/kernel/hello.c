/* What a new terminal begins with: a herring, for "silden" is Norwegian for "the herring", and beside it what PC this is. "hello" shows it again, "hello off" leaves it out */
#include "kernel.h"
#define OFF "/system/hello.cfg"
int term_width(int i, int *h), term_current(void), home_space(u64 *, u64 *), nv_kind(void), gpu_facts(char *o, int n, int *v); void pc_model(char *o, int n);
static const struct { const char *ink, *s; } fish[] = {
    { T_HI, "                 _,/|/|,_" },
    { T_HI, "          __.--''  ' ' ' ``--..__              _" },
    { T_HI, "      _.-' ~ ~ ~ ~ ~ ~ ~ ~ ~ ~ ~ ``--.._     ,/ )" },
    { T_TEXT, "   ,-' _  ) ) ) ) ) ) ) ) ) ) ) ) ) )  ``--'' /" },
    { T_TEXT, "  <   (o) )) ) ) ) ) ) ) ) ) ) ) ) ) ) )     (" },
    { T_TEXT, "   `-.___ ) ) ) ) ) ) ) ) ) ) ) ) )  _.--..   \\" },
    { T_SUB, "         ``--..__ ) ) ) ) ) __..--''       `\\  )" },
    { T_SUB, "                 \\|/''''''\\/                 `-'" } };
enum { FISH = sizeof fish / sizeof *fish, WIDE = 49, MOST = 12 };
static char line[MOST][200]; static int n, room_ = 120;      /* room_: for what is said, beside the herring */
static void say(const char *what, const char *f, ...) { char b[160]; va_list a; if (n >= MOST) return; va_start(a, f); vsnprintf(b, sizeof b, f, a); va_end(a); if (b[0]) snprintf(line[n++], sizeof line[0], T_SUB "%-10s" T_TEXT "%.*s", what, room_, b); }
void hello(void) {
    extern char user_name[]; int i, h, w = term_width(term_current(), &h), side = w >= WIDE + 46, v[4]; room_ = side ? w - WIDE - 3 - 10 : w > 30 ? w - 10 : 20; if (room_ > 120) room_ = 120; char b[160]; u64 t = ticks_ms() / 60000, a, f; n = 0;
    snprintf(line[n++], sizeof line[0], T_HI "%.60s" T_SUB "@" T_HI "sildenOS" T_TEXT, user_name); say("system", "sildenOS %s, %s", OS_VERSION, sys.snapshot); b[0] = 0; pc_model(b, sizeof b); { char *z = strstr(b, ", Default string"); if (!z) z = strstr(b, ", To be filled"); if (!z) z = strstr(b, ", To Be Filled"); if (z) *z = 0; } say("PC", "%s", b); say("processor", "%s", sys.cpu);
    if (gpu_facts(b, sizeof b, v)) say("graphics", "%s", nv_kind() == 0x2C02 ? "NVIDIA GeForce RTX 5080" : nv_kind() == 0x2C05 ? "NVIDIA GeForce RTX 5070 Ti" : b); say("memory", "%d of %d MB in use", (int)(mem_used() >> 20), (int)(sys.mem_total >> 20)); if (home_space(&a, &f)) say("/home", "%d of %d GB free", (int)(f >> 30), (int)(a >> 30));
    say("screen", "%dx%d", sys.xres, sys.yres); say("theme", "%s", sys.theme); if (t < 60) say("running", "%d min", (int)t); else say("running", "%d h %d min", (int)(t / 60), (int)(t % 60));
    snprintf(line[n++], sizeof line[0], "%-10s" T_TEXT "\xE2\x96\x88\xE2\x96\x88\xE2\x96\x88" T_HI "\xE2\x96\x88\xE2\x96\x88\xE2\x96\x88" T_SUB "\xE2\x96\x88\xE2\x96\x88\xE2\x96\x88" T_OK "\xE2\x96\x88\xE2\x96\x88\xE2\x96\x88" T_GW "\xE2\x96\x88\xE2\x96\x88\xE2\x96\x88" T_BAD "\xE2\x96\x88\xE2\x96\x88\xE2\x96\x88" T_PC "\xE2\x96\x88\xE2\x96\x88\xE2\x96\x88" T_TEXT, "");
    printf("\n"); if (side) { int top = (n - FISH) / 2; for (i = 0; i < n || i < top + FISH; i++) { int k = i - top, in = k >= 0 && k < FISH; printf("%s%-*s" T_TEXT "   %s\n", in ? fish[k].ink : T_TEXT, WIDE, in ? fish[k].s : "", i < n ? line[i] : ""); } }
    else { if (w > WIDE) for (i = 0; i < FISH; i++) printf("%s%s" T_TEXT "\n", fish[i].ink, fish[i].s); if (w > WIDE) printf("\n"); for (i = 0; i < n; i++) printf("%.*s\n", (int)sizeof line[0], line[i]); } printf("\n"); }
/* by itself, where somebody wants it */
void hello_new(void) { if (sys.safemode || sys.installer || exists(OFF) == 1) return; hello(); }
int c_hello(int c, char **v) { if (c > 1 && !strcmp(v[1], "off")) { if (!write_file(OFF, "off\n", 4)) { printf("This could not be saved.\n"); return 1; } printf("New terminals begin empty. " T_HI "hello on" T_TEXT " brings the herring back.\n"); return 0; } if (c > 1 && !strcmp(v[1], "on")) { remove_path(OFF); printf("New terminals begin with the herring.\n"); return 0; } if (c > 1) { printf("usage: hello [on | off]\n"); return 1; } hello(); return 0; }
