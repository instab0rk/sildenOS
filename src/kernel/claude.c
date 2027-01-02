/* claude: Claude Code, Anthropic's program for Linux, straight on sildenOS (lx.c). It is not part of sildenOS: it comes from Anthropic's own package on
 * registry.npmjs.org when you ask for it, and its checksum is compared before it is used. "claude connect" makes this PC one that can be
 * chosen on claude.ai/code. What it may see is what every program for Linux may see: /home and /programs, not /system, and the log of sildenOS (/proc/sildenos), which "connect" writes into /home/projects/CLAUDE.md. */
#include "kernel.h"
int lx_run(const char *path, int argc, char **argv), lx_service(const char *path, int argc, char **argv, int here); void lx_service_hide(int j, const char *say), lx_service_end(int j); int net_online(void), login_past(void); extern int locked;
/* The connection. "claude connect" makes it one that stays: a service (lx.c) that begins in the terminal, since Claude Code may have a question the first time, and goes on without it as soon as it is connected. From then on it comes by
 * itself after each start, once somebody has signed in to this PC and the network is there, and again when it ends. What it does is read from what Claude Code writes, and from the script below (ESC ] 777 ; word BEL, which a terminal does
 * not show). /system/claude.cfg: "on" */
enum { OFF, WAITS_NET, STARTS, SIGNIN, UP, AGAIN, SIGNED_OUT, MISSING, WRONG }; static int st, job_, wanted = -1, tries, part_, stop_; static u64 next_at, since; static char url[300], said[200];
static const char *const words[] = { "Not connected", "Waits for the network", "Connecting ...", "Waits for you to sign in", "Connected", "The connection is gone. Trying again ...", "Signed out", "Not installed yet", "It ended" };
static void now_(int s) { if (s == st) return; if (s == UP) said[0] = 0; klog("claude: %s%s%s\n", words[s], s >= AGAIN && said[0] ? ": " : "", s >= AGAIN ? said : ""); if (s == UP) since = ticks_ms(), tries = 0; if (s == SIGNED_OUT && st && !locked) notify(C_GW, "claude window", "Claude Code is signed out", "This PC cannot be chosen on claude.ai/code any more. Enter opens it"); st = s; redraw(); }
static void line_(const char *l) {
    const char *p = strstr(l, "https://claude.ai/"); int n = 0; if (p && st != SIGNIN) { while (p[n] > 32 && n < 299) url[n] = p[n], n++; url[n] = 0; }
    if (strstr(l, "Reconnecting")) { if (st == UP) now_(AGAIN); return; } if (st != SIGNIN && (strstr(l, "Connected") || strstr(l, "Capacity:") || strstr(l, "Continue coding"))) { now_(UP); return; }
    for (p = l; *p && (*p | 32) - 'a' >= 26u; p++); if (strlen(p) > 5 && (st != UP || strstr(p, "rror"))) snprintf(said, sizeof said, "%s", p);
}
void claude_saw(const u8 *s, int n) {
    static char l[400], e[80]; static int nl, ne;
    while (n--) { u8 c = *s++;
        if (ne) { if (ne < 79) e[ne++] = (char)c; else e[2] = e[3], e[3] = (char)c, ne = 4;
            if (e[1] == ']' ? c == 7 || (c == '\\' && ne > 2 && e[ne - 2] == 27) : e[1] == '[' ? ne > 2 && c >= 64 : ne >= (e[1] >= 32 && e[1] < 48 ? 3 : 2)) {
                e[ne - 1] = 0; if (!strncmp(e, "\033]777;", 6)) { const char *w = e + 6; if (!strcmp(w, "stop")) { wanted = 0; stop_ = 1; } else now_(!strcmp(w, "signin") ? SIGNIN : !strcmp(w, "out") ? SIGNED_OUT : !strcmp(w, "missing") ? MISSING : !strcmp(w, "again") ? AGAIN : STARTS); } else if (e[1] == '[' && (c == 'A' || c == 'H' || c == 'B' || c == 'E')) { l[nl] = 0; line_(l); nl = 0; } else if (e[1] == '[' && (c == 'C' || c == 'G') && nl < 398) l[nl++] = ' ';
                ne = 0; } continue; }
        if (c == 27) e[0] = 27, ne = 1; else if (c == '\n' || c == '\r') { l[nl] = 0; if (nl) line_(l); nl = 0; } else if (c >= 32 && nl < 399) l[nl++] = (char)c; }
    l[nl] = 0; if (strstr(l, "Connected") || strstr(l, "Capacity:")) line_(l); if (st == UP) part_ = 1; }
static void apart(void) { part_ = 0; lx_service_hide(job_, "\n" T_OK "Connected." T_TEXT " This PC can be chosen on claude.ai/code. That goes on in the background, also after the next start. " T_HI "claude status" T_TEXT ", " T_HI "claude disconnect" T_TEXT "\n");
}
void claude_over(int code, const char *why) { int s = st; job_ = 0; if (why && why[0]) snprintf(said, sizeof said, "%s", why); if (wanted != 1) { st = OFF; redraw(); return; } if (s == SIGNED_OUT || s == MISSING) return; if (s == SIGNIN) { now_(SIGNED_OUT); return; } tries++; next_at = ticks_ms() + (tries > 5 ? 300000 : 10000 << (tries - 1)); now_(WRONG); }
static void keep(int on) { wanted = on; if (on) write_file("/system/claude.cfg", "on\n", 3); else if (exists("/system/claude.cfg")) remove_path("/system/claude.cfg"); }
static const char script[] =
    "D=/home/.claude-code; P=https://registry.npmjs.org/@anthropic-ai/claude-code-linux-x64/latest\n"
    "get() {\n"
    "  echo 'Asking for the newest version ...'; j=$(curl -fsS --max-time 60 $P) || { echo 'registry.npmjs.org does not answer. Is the network connected?'; return 1; }\n"
    "  u=$(printf %s \"$j\" | sed -n 's/.*\"tarball\":\"\\([^\"]*\\)\".*/\\1/p'); s=$(printf %s \"$j\" | sed -n 's/.*\"integrity\":\"sha512-\\([^\"]*\\)\".*/\\1/p')\n"
    "  case \"$u\" in https://registry.npmjs.org/@anthropic-ai/*) ;; *) echo 'The answer was not understood.'; return 1;; esac; [ -n \"$s\" ] || { echo 'There is no checksum.'; return 1; }\n"
    "  mkdir -p $D && cd $D || return 1; echo \"Fetching ${u##*/} (about 170 MB) ...\"; curl -fsS -o new.tgz \"$u\" || { rm -f new.tgz; echo 'It did not arrive.'; return 1; }\n"
    "  a=$(sha512sum new.tgz); w=$(printf %s \"$s\" | base64 -d | od -An -v -tx1 | tr -d ' \\n'); [ \"${a%% *}\" = \"$w\" ] || { rm -f new.tgz; echo 'The checksum is wrong. It was not installed.'; return 1; }\n"
    "  echo 'The checksum is right. Unpacking ...'; tar xzf new.tgz --strip-components=1 package/claude; r=$?; rm -f new.tgz; [ $r = 0 ] || { rm -f claude; echo 'Unpacking failed. Is there 700 MB of room in /home?'; return 1; }\n"
    "  ./claude --version\n"
    "}\n"
    "F=/home/.claude/start-folder\n"
    "if [ \"$1\" = folder ]; then if [ -z \"$2\" ]; then d=$(cat $F 2>/dev/null); echo \"Claude Code starts in ${d:-/home/projects}, or in the folder below /home you are in\"; exit; fi\n"
    "  d=$(cd -- \"$2\" 2>/dev/null && pwd -P); case \"$d\" in /home/?*) mkdir -p /home/.claude; printf '%s\\n' \"$d\" > $F && echo \"From now on Claude Code starts in $d\"; exit;; *) echo 'That has to be a folder below /home that is there'; exit 1;; esac; fi\n"
    "export DISABLE_AUTOUPDATER=1; [ \"$1\" = install ] && { get; exit; }; [ -x $D/claude ] || get || exit 1\n"
    "say() { printf '\\033]777;%s\\007' \"$1\"; }\n"
    "if [ \"$1\" = serve ]; then trap 'say stop; exit 130' INT\n"
    "  if ! $D/claude auth status >/dev/null 2>&1; then [ \"$2\" = here ] || { say out; exit 3; }; say signin; echo; echo 'Sign in: highlight the address below, Ctrl+C, and open it in Firefox (Start+B). Copy the code you get there,'; echo 'click on this terminal again, and press Ctrl+V and Enter.'; echo; $D/claude auth login --claudeai || { say out; exit 3; }; fi\n"
    "  mkdir -p /home/projects; cd /home/projects; [ -e CLAUDE.md ] || printf '%s\\n' 'This PC runs sildenOS (github.com/instab0rk/sildenOS). There is no Linux below: sildenOS itself runs the programs for Linux.' 'What sildenOS says, only for reading, with seconds since the start. Read a file again for what is new:' '- /proc/sildenos/log    this start, also what Steam and the graphics card said' '- /proc/sildenos/last   the start before this one' '- /proc/sildenos/crash  the last start that did not end properly' '- /proc/sildenos/wifi   Wi-Fi' > CLAUDE.md\n"
    "  n=5; first=; while :; do say starts; t=$SECONDS; $D/claude remote-control $first; d=$((SECONDS-t)); [ $d -gt 120 ] && { n=5; first=--no-create-session-in-dir; }\n"
    "    $D/claude auth status >/dev/null 2>&1 || { say out; exit 3; }; say again; sleep $n; n=$((n*2)); [ $n -gt 300 ] && n=300; done\n"
    "fi\n"
    "case $PWD/ in /home/?*/) ;; *) d=$(cat $F 2>/dev/null); [ -n \"$d\" ] && [ -d \"$d\" ] || { d=/home/projects; mkdir -p $d; }; cd -- \"$d\";; esac; export TERM=xterm-256color COLORTERM=truecolor\n"
    /* pictures: on Ctrl+V Claude Code asks wl-paste what is on the clipboard (lx.c, lx_paste_picture) */
    "b=/run/claude-bin; mkdir -p $b; printf '%s\\n' '#!/bin/sh' 'f=/proc/sildenos/clipboard; [ -r $f ] && head -c 1 $f >/dev/null 2>&1 || { echo \"Nothing is copied\" >&2; exit 1; }' 'case \"$*\" in *-l*) echo image/png;; *image/png*) exec cat $f;; *) exit 1;; esac' > $b/wl-paste; chmod 755 $b/wl-paste; export PATH=$b:$PATH\n"
    /* with the PC: the last chat of the folder it starts in, or a new one when there is none yet */
    "if [ \"$1\" = boot ]; then d=$(cat $F 2>/dev/null); [ -n \"$d\" ] && [ -d \"$d\" ] || { d=/home/projects; mkdir -p $d; }; cd -- \"$d\"; n=$(pwd -P | sed 's/[^A-Za-z0-9]/-/g'); set --; for f in \"/home/.claude/projects/$n\"/*.jsonl; do [ -s \"$f\" ] && set -- --continue; done; fi\n"
    "exec $D/claude \"$@\"\n";
/* the add-on that comes with sildenOS (src/claude/silden-chat): who says what, the chats and the details beside it, pictures in the chat. It goes where Claude Code looks
 * for add-ons of its own, once for each version: who takes it away is left without it, and one that was there before is kept */
#define ADDON "/home/.claude/skills/silden-chat"
static void addon(void) {
    char from[200], p[260], *n, *o; static int done; if (done) return; done = 1; snprintf(from, sizeof from, "/system/snap/%s/src/claude/silden-chat", sys.snapshot); snprintf(p, sizeof p, "%s/.claude-plugin/plugin.json", from);
    if (!(n = read_file(p, 0))) return; o = read_file("/system/claude-addon.cfg", 0);
    if (!o || strcmp(o, n)) {
        if (exists(ADDON) == 2) { char *h = read_file(ADDON "/.claude-plugin/plugin.json", 0); if (!h || strcmp(h, n)) { make_dir("/home/before-upgrade"); remove_path("/home/before-upgrade/silden-chat"); copy_path(ADDON, "/home/before-upgrade/silden-chat"); } free(h); remove_path(ADDON); }
        make_dir("/home/.claude"); make_dir("/home/.claude/skills"); if (copy_path(from, ADDON)) { write_note("/system/claude-addon.cfg", n); klog("claude: the add-on silden-chat is in " ADDON "\n"); } else klog("claude: the add-on silden-chat could not be written\n");
    }
    free(n); free(o);
}
static int begin(int here) { addon(); char *a[6]; int n = 4; if (here) a[n++] = "serve", a[n++] = "here"; else a[n++] = "serve"; a[0] = "bash"; a[1] = "-c"; a[2] = (char *)script; a[3] = "claude"; said[0] = 0; job_ = 0; now_(STARTS); return (job_ = lx_service("/bin/bash", n, a, here)) != 0; }
static int there(void) { return exists("/system/linux/system.img") == 1 && exists("/home/.claude-code/claude") == 1; }
/* main, often */
void claude_tick(void) {
    static u64 look; if (part_ && job_) apart(); if (stop_) keep(0), stop_ = 0; if (ticks_ms() < look) return; look = ticks_ms() + 1000; if (sys.safemode || sys.installer) return; if (!login_past()) return; if (wanted < 0) { wanted = exists("/system/claude.cfg") == 1; }
    if (!wanted || job_ || ticks_ms() < next_at || st == SIGNED_OUT || st == MISSING) return; if (!net_online()) { now_(WAITS_NET); return; } if (!there()) { now_(MISSING); return; } begin(0);
}
/* the programs for Linux have to end, for example because their image is replaced: it comes back by itself */
void claude_rest(void) { if (job_) { next_at = ticks_ms() + 5000; tries = 0; lx_service_end(job_); st = wanted == 1 ? WAITS_NET : OFF; } }
/* for the window: what it does, a sentence about that, the address, and whether it is wanted */
int claude_state(const char **w, const char **more, const char **at, int *on, int *secs) { *w = words[st]; *more = st >= AGAIN ? said : ""; *at = st == UP && url[0] ? url : "https://claude.ai/code"; *on = wanted == 1; *secs = st == UP ? (int)((ticks_ms() - since) / 1000) : 0; return st; }
/* "claude boot on" (SETTINGS, Startup programs): after the start of the PC the first terminal opens Claude Code with the last chat, as if "claude boot now" had been typed there (term.c asks claude_due). Once somebody has signed in, and when the network is
 * there or half a minute has passed. A command typed before that stops it, and after a crash it is left out once, so that it can never keep the PC from starting. /system/claude-boot.cfg: "on" */
#define BOOT_ "/system/claude-boot.cfg"
static int boot_ = -1; static u64 boot_at; int log_crashed(void);
void claude_typed(void) { if (boot_ == 1) set_status(C_TEXT, "Ready"); boot_ = 0; }
int claude_wait(int w) { return boot_ && (w < 0 || w > 500) ? 500 : w; }      /* how long the prompt may wait for a key */
int claude_due(void) {
    if (!boot_) return 0; if (sys.safemode || sys.installer) { boot_ = 0; return 0; } if (!login_past()) return 0;
    if (boot_ < 0) { boot_ = 0; if (exists(BOOT_) != 1) return 0; if (!there()) { klog("claude: not installed, so it does not open with the PC\n"); return 0; }
        if (log_crashed()) { klog("claude: the last start did not end properly, so it does not open with the PC this time\n"); notify(C_GW, "", "Claude Code was left out", "The last start did not end properly. claude boot now opens it"); return 0; }
        boot_ = 1; boot_at = ticks_ms(); if (!net_online()) set_status(C_TEXT, "Claude Code opens when the network is there. Typing a command stops that"); }
    if (!net_online() && ticks_ms() - boot_at < 30000) return 0; klog("claude: opens with the PC, %s\n", net_online() ? "the network is there" : "without a network"); boot_ = 0; set_status(C_TEXT, "Ready"); return 1;
}
int c_claude(int c, char **v) {
    char *a[40]; int i, n = 4; extern int cmd_tail; const char *w = c > 1 ? v[1] : "";
    if (!strcmp(w, "help")) { printf(T_HI "claude" T_TEXT "               Claude Code in this terminal, in /home/projects or the folder below /home you are in\n" T_HI "claude folder" T_TEXT "        where it starts (claude folder /home/projects/name changes that; in /home itself it would ask about trust every time)\n" T_HI "claude connect" T_TEXT "       makes this PC one that can be chosen on claude.ai/code, now and after every start\n" T_HI "claude disconnect" T_TEXT "    ends that\n" T_HI "claude status" T_TEXT "        what it does now\n" T_HI "claude window" T_TEXT "        the same as a window\n" T_HI "claude boot on" T_TEXT "       it opens with the PC and goes on with the last chat (off ends that, now does it at once)\n" T_HI "claude build on" T_TEXT "      it may build sildenOS and ask for a restart (off ends that)\n" T_HI "claude -p" T_TEXT " \"question\" one answer here\n" T_HI "claude install" T_TEXT "       fetches the newest version; the first use does that by itself\n" T_HI "claude auth logout" T_TEXT "   signs out\n" T_SUB "Claude Code is a program by Anthropic. It can read and change what is in /home, read the log of sildenOS, and needs an account there." T_TEXT "\n"); return 0; }
    if (!strcmp(w, "web")) { void firefox_open(const char *what); firefox_open(st == UP && url[0] ? url : "https://claude.ai/code"); return 0; }
    if (!strcmp(w, "build")) { int c_claude_build(const char *w); return c_claude_build(c > 2 ? v[2] : ""); }
    if (!strcmp(w, "boot") && (c < 3 || strcmp(v[2], "now"))) {
        const char *s = c > 2 ? v[2] : ""; if (!*s) { printf("Claude Code %s with the PC.\n" T_HI "claude boot on" T_TEXT ", " T_HI "off" T_TEXT "\n", exists(BOOT_) == 1 ? "opens" : "does not open"); return 0; } if (strcmp(s, "on") && strcmp(s, "off")) { printf("usage: claude boot on|off|now\n"); return 1; }
        if (sys.readonly) { printf("Read-only: that cannot be saved.\n"); return 1; } if (!strcmp(s, "off")) { if (exists(BOOT_) == 1) remove_path(BOOT_); if (exists(BOOT_) == 1) { printf("That could not be saved.\n"); return 1; } claude_typed(); printf("Claude Code does not open with the PC any more.\n"); return 0; }
        if (!write_file(BOOT_, "on\n", 3)) { printf("That could not be saved.\n"); return 1; } printf("From now on Claude Code opens with the PC and goes on with the last chat.\n"); return 0; }
    if (!strcmp(w, "window")) { void win_toggle(const char *name); win_toggle("claude"); return 0; }
    if (!strcmp(w, "disconnect") || (!strcmp(w, "stay") && c > 2 && !strcmp(v[2], "off"))) { keep(0); if (job_) lx_service_end(job_); st = OFF; redraw(); printf("This PC cannot be chosen on claude.ai/code any more.\n"); return 0; }
    if (!strcmp(w, "status")) { printf("%s%s" T_TEXT, st == UP ? T_OK : st >= AGAIN ? T_BAD : T_TEXT, words[st]); if (st >= AGAIN && said[0]) printf(": %s", said); if (st == UP) printf(" for %d min. %s", (int)((ticks_ms() - since) / 60000), url[0] ? url : "https://claude.ai/code"); printf("\n"); if (st == SIGNED_OUT || st == MISSING || st == OFF) printf(T_HI "claude connect" T_TEXT " connects it\n"); return 0; }
    if (exists("/system/linux/system.img") != 1) { printf("The programs it needs come with Firefox: type " T_HI "firefox install" T_TEXT ".\n"); return 1; }
    if (!strcmp(w, "stay")) { keep(1); next_at = 0; if (st == SIGNED_OUT || st == MISSING) st = OFF; printf("This PC connects by itself from now on.\n"); return 0; }
    if (!strcmp(w, "connect")) {
        if (st == UP) { printf(T_OK "It is connected." T_TEXT " %s\n", url[0] ? url : "https://claude.ai/code"); return 0; } keep(1); if (job_) lx_service_end(job_); next_at = 0; tries = 0; printf("Then this PC can be chosen on claude.ai/code, with the folder /home/projects: whoever is signed in there as you can read and change /home from afar.\n");
        i = cmd_tail; cmd_tail = 0; if (!begin(i)) { printf("It could not be started%s%s\n", said[0] ? ": " : "", said); return 1; } return 0; }
    if (!strcmp(w, "install") && job_) claude_rest(), next_at = ticks_ms() + 600000;
    addon(); a[0] = "bash"; a[1] = "-c"; a[2] = (char *)script; a[3] = "claude"; for (i = 1; i < c && n < 40; i++) a[n++] = v[i]; { extern int lx_claude; lx_claude = 1; i = lx_run("/bin/bash", n, a); lx_claude = 0; return i; }
}
