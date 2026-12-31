/* claude: Claude Code, Anthropic's program for Linux, straight on sildenOS (lx.c). It is not part of sildenOS: it comes from Anthropic's own package on
 * registry.npmjs.org when you ask for it, and its checksum is compared before it is used. "claude connect" makes this PC one that can be
 * chosen on claude.ai/code. What it may see is what every program for Linux may see: /home and /programs, not /system, and the log of sildenOS (/proc/sildenos), which "connect" writes into /home/projects/CLAUDE.md. */
#include "kernel.h"
int lx_run(const char *path, int argc, char **argv);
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
    "export DISABLE_AUTOUPDATER=1; [ \"$1\" = install ] && { get; exit; }; [ -x $D/claude ] || get || exit 1\n"
    "if [ \"$1\" = connect ]; then\n"
    "  $D/claude auth status >/dev/null 2>&1 || { echo; echo 'Sign in: highlight the address below, Ctrl+C, and open it in Firefox (Start+B). Copy the code you get there,'; echo 'click on this terminal again, and press Ctrl+V and Enter.'; echo; $D/claude auth login --claudeai || exit 1; }\n"
    "  mkdir -p /home/projects; cd /home/projects; [ -e CLAUDE.md ] || printf '%s\\n' 'This PC runs sildenOS (github.com/instab0rk/sildenOS). There is no Linux below: sildenOS itself runs the programs for Linux.' 'What sildenOS says, only for reading, with seconds since the start. Read a file again for what is new:' '- /proc/sildenos/log    this start, also what Steam and the graphics card said' '- /proc/sildenos/last   the start before this one' '- /proc/sildenos/crash  the last start that did not end properly' '- /proc/sildenos/wifi   Wi-Fi' > CLAUDE.md; echo; echo 'This PC can now be chosen on claude.ai/code, with the folder /home/projects. Ctrl+C ends that.'; exec $D/claude remote-control\n"
    "fi\n"
    "exec $D/claude \"$@\"\n";
int c_claude(int c, char **v) {
    char *a[40]; int i, n = 4;
    if (c < 2) { printf(T_HI "claude connect" T_TEXT "       signs in, and makes this PC one that can be chosen on claude.ai/code\n" T_HI "claude -p" T_TEXT " \"question\" one answer here\n" T_HI "claude install" T_TEXT "       fetches the newest version; the first use does that by itself\n" T_HI "claude auth logout" T_TEXT "   signs out\n" T_SUB "Claude Code is a program by Anthropic. It can read and change what is in /home, read the log of sildenOS, and needs an account there.\nIts full-screen view does not work in this terminal yet." T_TEXT "\n"); return 0; }
    if (exists("/system/linux/system.img") != 1) { printf("The programs it needs come with Firefox: type " T_HI "firefox install" T_TEXT ".\n"); return 1; }
    a[0] = "bash"; a[1] = "-c"; a[2] = (char *)script; a[3] = "claude"; for (i = 1; i < c && n < 40; i++) a[n++] = v[i]; return lx_run("/bin/bash", n, a);
}
