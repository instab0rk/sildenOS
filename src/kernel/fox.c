/* Firefox without a Linux: it runs as a program of lx.c, and this stands between it and the WEB tab (linux.c). All of this belongs to the main core.
 * The tab was made for the Linux of vm.c, and speaks to it in the words of a PC: keys and a pointer as Linux counts them (input-event-codes.h), and short lines of text. The web_...
 * functions are what it calls; they go to the virtual machine, or to what is here ("browser how direct | vm").
 *
 * Firefox lives in /home/.firefox: app (as Mozilla packs it, and as it updates itself), profile, and what else it puts in its home folder. Of the rest of /home it sees only the
 * downloads (lxfs.c), of the PC nothing. A small dbus-daemon runs beside it: through that a second "firefox <address>" finds the first one.
 *
 * Discord is a second program of that kind, in a tab of its own: their own one for Linux, with a folder of its own, /home/.discord. AT says whose turn it is: 0 Firefox, 1 Discord, 2 Steam; it follows
 * from the seat (web_seat() in linux.c). And Steam is a third, unless it was started with "steam old": it
 * lives in /home/.games, and its windows are X11's, so xwayland-satellite and Xwayland (linux/games.sh) stand between them and wl.c. PulseAudio mixes the sound of all. It is a job of its own, so that it stays when one of them goes. */
#include "lx.h"
#undef ENOENT
#undef ERANGE
#include "vm.h"
#include "fox.h"
extern u32 clip_count, clip_linux; static int direct = 1; static char from_[400], sums_[300], more__[400], tz_[60];
/* seat_: for whom the web_... functions work just now (web_seat() in linux.c): 0 the WEB tab, 1 the STEAM tab, which has the virtual machine, or with steam_direct a program here, 2 the DISCORD tab, 3 WINDOW: whatever was started in a terminal and opens a window. That one is not started or ended here, so it is not among the APPS */
extern int steam_on; int steam_direct, seat_, web_seat(int k); static int still_;
enum { APPS = 3 }; typedef struct { const char *name, *log, *home, *there; int seat, job, extra; } App; extern const App app_[APPS + 1];      /* there: a file that is there when it is installed. extra: the job for what installs it, or opens an address */
const App app_[APPS + 1] = { { "Firefox", "firefox", "/home/.firefox", "/home/.firefox/app/firefox", 0, J_FOX, J_FOX + 1 }, { "Discord", "discord", "/home/.discord", "/home/.discord/version", 2, J_DISCORD, J_DISCORD + 1 }, { "Steam", "steam", "/home/.games", "/home/.games/steam/.local/share/Steam/steamrt64/steam", 1, J_STEAM, J_STEAM + 1 }, { "The program", "program", "/home", "/home", 3, 0, 0 } };
#define AT (seat_ == 3 ? 3 : seat_ == 2 ? 1 : seat_ == 1 && steam_direct ? 2 : 0)
#define PC (seat_ == 1 && !steam_direct)      /* it is Steam in the virtual machine, and nothing of what is here */
#define VM_FOR (steam_on && !steam_direct)      /* the seat that the virtual machine belongs to */
#define NR(k) ((k) == 3 ? 3 : (k) == 2 ? 1 : (k) == 1 ? 2 : 0)
#define HAS(k) ((k) != 1 || steam_direct)
#define APP (app_[AT])
static struct Now { int runs, installing, rests, asked; u64 off, kill; char ended[200], first[400], more[6][400]; u32 drawn; int nmore, x, y, moved, zooms, dx, dy; u64 since, sized[VIEWS], late; } now__[APPS + 1];      /* more: addresses that wait until Firefox has a window and the one before is through */
#define NOW (now__[AT])
#define up NOW.runs
#define installing_ NOW.installing
#define frozen NOW.rests
#define asked_off NOW.asked
#define off_at NOW.off
#define off_kill NOW.kill
#define ended NOW.ended
#define first_ NOW.first
#define more_ NOW.more
#define nmore NOW.nmore
#define drawn0 NOW.drawn
#define DESK (&fox_[AT])
static int any_up(void) { int i; for (i = 0; i < APPS; i++) if (now__[i].runs) return 1; return 0; }
void job_say(int j); extern u32 wl_pictures;
size_t strcspn_(const char *s, const char *of) { size_t n = 0; while (s[n] && !strchr(of, s[n])) n++; return n; }
/* ---- what runs ---- */
static const char INSTALL[] =
    "fail() { echo \"@failed $*\"; exit 1; }; say() { echo \"@progress $*\"; }; H=/home/.firefox\n"
    "get() { curl -fsSL --connect-timeout 15 --retry 4 --retry-delay 2 --retry-all-errors \"$@\"; }\n"
    "from=${FROM:-\"https://download.mozilla.org/?product=firefox-latest-ssl&os=linux64&lang=en-US\"}; sums=${SUMS:-https://archive.mozilla.org/pub/firefox/releases}\n"
    "mkdir -p $H || fail \"/home cannot be written to\"; say 2 \"asking Mozilla for the newest version\"\n"
    "head=$(get -I -w '\\nurl %{url_effective}\\n' \"$from\" 2>/tmp/err) || fail \"Mozilla's server does not answer: $(tail -1 /tmp/err | cut -c1-120)\"\n"
    "url=$(sed -n 's/^url //p' <<<\"$head\" | tail -1); size=$(tr -d '\\r' <<<\"$head\" | sed -n 's/^[Cc]ontent-[Ll]ength: *//p' | tail -1); size=${size:-0}\n"
    "v=$(sed -n 's,.*/releases/\\([^/]*\\)/.*,\\1,p' <<<\"$url\"); name=${url##*/}; name=${name//%20/ }; f=$H/download.part\n"
    "[ -n \"$v\" ] || fail \"an unexpected answer from Mozilla ($url)\"\n"
    "rm -rf \"$f\" $H/app.new; mb=$((size / 1000000)); say 4 \"downloading Firefox $v\"\n"
    "get -o \"$f\" \"$url\" 2>/tmp/err & p=$!\n"
    "while kill -0 $p 2>/dev/null; do n=$(stat -c %s \"$f\" 2>/dev/null || echo 0); [ \"$size\" -gt 0 ] && say $((4 + n * 76 / size)) \"downloading Firefox $v, $((n / 1000000)) of $mb MB\"; sleep .5; done\n"
    "wait $p || fail \"the download stopped: $(tail -1 /tmp/err | cut -c1-120)\"; say 82 \"checking it\"\n"
    "want=$(get \"$sums/$v/SHA256SUMS\" 2>/dev/null | while read -r h n; do n=${n#\\*}; n=${n#./}; [ \"$n\" = \"linux-x86_64/en-US/$name\" ] && [ ${#h} = 64 ] && echo \"$h\"; done | head -1); have=$(sha256sum \"$f\" | cut -d' ' -f1)\n"
    "if [ -n \"$want\" ]; then [ \"$want\" = \"$have\" ] || { rm -f \"$f\"; fail \"the download is damaged (its checksum is wrong). Try again\"; }; echo \"checksum right\"; else echo \"no list of checksums for $v: relying on the encrypted connection\"; fi\n"
    "say 85 \"unpacking\"; mkdir -p $H/app.new; tar xf \"$f\" -C $H/app.new --strip-components=1 --no-same-owner --no-same-permissions 2>/tmp/err || fail \"it cannot be unpacked: $(tail -1 /tmp/err | cut -c1-120)\"\n"
    "rm -f \"$f\"; [ -e $H/app.new/firefox ] || fail \"there is no Firefox in it\"; rm -rf $H/app; mv $H/app.new $H/app || fail \"it cannot be put in its place\"; say 100 \"starting Firefox $v\"\n";
static const char START[] =
    "H=/home/.firefox; mkdir -p $H/profile $H/.config /home/downloads; printf 'XDG_DOWNLOAD_DIR=\"/home/downloads\"\\n' > $H/.config/user-dirs.dirs\n"
    "old=/run/old-firefox.img; if [ ! -e $H/app/firefox ] && [ -s $old ]; then t=$H/old; rm -rf $t; mkdir -p $t/p $t/c\n"      /* until 1.81 it had a disk of its own, for its virtual machine: from there, without the internet */
    "  echo '@progress 10 moving Firefox out of its virtual machine'; exec 9<>$old; e2fsck -y -E journal_only $old >/dev/null 2>&1; debugfs -n -c -R \"rdump /firefox $t\" $old >/dev/null 2>&1; echo '@progress 60 moving your bookmarks, passwords and sign-ins'\n"
    "  debugfs -n -c -R \"rdump /silden/.mozilla $t/p\" $old >/dev/null 2>&1; debugfs -n -c -R \"rdump /silden/.config $t/c\" $old >/dev/null 2>&1; p=; for i in $t/p/.mozilla/firefox/*/prefs.js $t/c/.config/mozilla/firefox/*/prefs.js; do [ -e \"$i\" ] && { [ -z \"$p\" ] || [ \"$i\" -nt \"$p/prefs.js\" ]; } && p=${i%/*}; done\n"
    "  if [ -n \"$p\" ] && [ ! -e $H/profile/prefs.js ]; then rm -rf \"$p\"/{lock,.parentlock,cache2,startupCache}; sed -i 's,/home/silden/sildenOS,/home,g' \"$p/prefs.js\"; rm -rf $H/profile; mv \"$p\" $H/profile; echo 'its profile came along'; fi\n"
    "  [ -e $t/firefox/firefox ] && [ -e $t/firefox/libxul.so ] && { rm -rf $H/app; mv $t/firefox $H/app; }; rm -rf $t; exec 9>&-; fi\n"
    "[ -e $H/app/firefox ] || { echo @missing; exit 0; }; [ -e $H/app/defaults/pref/sildenos.js ] || { printf '// sildenOS (the first line is never read): the wheel together with the Start key zooms smoothly, for two fingers that go apart\\ndefaultPref(\"mousewheel.with_meta.action\", 5);\\n' > $H/app/sildenos.cfg; printf 'pref(\"general.config.filename\", \"sildenos.cfg\");\\npref(\"general.config.obscure_value\", 0);\\n' > $H/app/defaults/pref/sildenos.js; }\n"
    "echo \"@firefox $(sed -n 's/^Version=//p' $H/app/application.ini | head -1)\"\n"
    "echo @at folders; dbus-daemon --session --address=unix:path=/run/user/1000/bus --nofork --nosyslog --nopidfile >/dev/null 2>&1 &\n"
    "for i in 1 2 3 4 5 6 7 8 9; do [ -S /run/user/1000/bus ] && break; sleep .05; done; echo @at messages\n"
    "exec $H/app/firefox --profile $H/profile \"$@\"\n";
/* PulseAudio, for all of them together. names() gives its devices the names that /proc/sildenos/sounds has (mic_names in mic.c), and each microphone a source of its own, as they come and go. Each may use it without a proof of who it is: whoever reaches its socket is a program of ours */
static const char SOUND[] = "mkdir -p $XDG_RUNTIME_DIR $HOME; rm -rf $XDG_RUNTIME_DIR/pulse; a=(); [ -e /dev/mic ] && a=(-L 'module-pipe-source file=/dev/mic source_name=sildenOSmic format=s16le rate=48000 channels=1'); names() { exec 9<>$XDG_RUNTIME_DIR/tick; local q='\"' was= l k n m=() h i=(); until pactl info; do kill -0 $$ || return; sleep .3; done; while kill -0 $$; do mapfile -t l < /proc/sildenos/sounds; if [ \"${l[*]}\" != \"$was\" ]; then h=(); for n in \"${l[@]}\"; do k=${n%% *}; n=${n#* }; case $k in out) pacmd \"update-sink-proplist sildenOS device.description=$q$n$q\";; in) pacmd \"update-source-proplist sildenOSmic device.description=$q$n$q\";; *) h[k]=$n;; esac; done; for k in 1 2 3 4 5 6; do [ \"${h[k]}\" = \"${i[k]}\" ] && continue; [ \"${m[k]}\" ] && pactl unload-module ${m[k]}; m[k]=; [ \"${h[k]}\" ] && m[k]=$(pactl load-module module-pipe-source \"file=/dev/mic$k source_name=sildenOSmic$k format=s16le rate=48000 channels=1 source_properties=${q}device.description='${h[k]}'$q\"); i[k]=${h[k]}; done; pacmd set-default-source sildenOSmic; was=\"${l[*]}\"; fi; read -t 2 -u 9; [ $? -gt 128 ] || sleep 2; done; }; rm -f $XDG_RUNTIME_DIR/tick; mkfifo $XDG_RUNTIME_DIR/tick; names > /dev/null 2>&1 & exec pulseaudio -n --daemonize=no --use-pid-file=yes --exit-idle-time=-1 --realtime=no --high-priority=no --log-level=error -L 'module-native-protocol-unix auth-anonymous=1' -L module-cli-protocol-unix -L 'module-pipe-sink file=/dev/sound sink_name=sildenOS format=s16le rate=48000 channels=2' \"${a[@]}\" -L 'module-suspend-on-idle timeout=3' 2>&1\n";
/* Discord. What one downloads from them is only a small program that fetches the rest (updater_bootstrap): it knows size and SHA-256 of every part, and refuses what does not fit. The small one itself
 * comes over an encrypted connection from their own servers, and its size and checksum have to be those that the server names. "version" is written last: only then it is installed */
static const char DGET[] =
    "fail() { echo \"@failed $*\"; exit 1; }; say() { echo \"@progress $*\"; }; H=/home/.discord\n"
    "get() { curl -fsSL --proto '=https' --connect-timeout 15 --retry 4 --retry-delay 2 --retry-all-errors \"$@\"; }\n"
    "[ -e /usr/lib/x86_64-linux-gnu/libnss3.so ] || fail \"the programs for Linux on this disk are too old for Discord. Start from the USB stick and type upgrade\"\n"
    "mkdir -p $H || fail \"/home cannot be written to\"; rm -f $H/version; say 1 \"asking Discord for the newest version\"\n"
    "head=$(get -I -w '\\nurl %{url_effective}\\n' \"${FROM:-https://discord.com/api/download?platform=linux&format=tar.gz}\" 2>/tmp/derr) || fail \"Discord's server does not answer: $(tail -1 /tmp/derr | cut -c1-120)\"\n"
    "head=$(tr -d '\\r' <<<\"$head\"); url=$(sed -n 's/^url //p' <<<\"$head\" | tail -1); size=$(sed -n 's/^[Cc]ontent-[Ll]ength: *//p' <<<\"$head\" | tail -1); sum=$(sed -n 's/^x-goog-hash:.*md5=//Ip' <<<\"$head\" | tail -1)\n"
    "case $url in https://*.discordapp.net/*.tar.gz|https://*.discord.com/*.tar.gz) ;; *) fail \"an unexpected answer from Discord ($(cut -c1-120 <<<\"$url\"))\";; esac\n"
    "f=$H/download.part; rm -rf $f $H/get; say 2 \"downloading what installs it\"; get -o $f \"$url\" 2>/tmp/derr || fail \"the download stopped: $(tail -1 /tmp/derr | cut -c1-120)\"\n"
    "[ -z \"$size\" ] || [ \"$size\" = \"$(stat -c %s $f)\" ] || fail \"the download is not complete. Try again\"\n"
    "[ -z \"$sum\" ] || [ \"$(base64 -d <<<\"$sum\" | od -An -tx1 | tr -d ' \\n')\" = \"$(md5sum $f | cut -d' ' -f1)\" ] || { rm -f $f; fail \"the download is damaged (its checksum is wrong). Try again\"; }\n"
    "mkdir -p $H/get $H/app; tar xf $f -C $H/get --strip-components=1 --no-same-owner --no-same-permissions 2>/tmp/derr || fail \"it cannot be unpacked: $(tail -1 /tmp/derr | cut -c1-120)\"; rm -f $f; [ -e $H/get/updater_bootstrap ] || fail \"there is nothing in it that installs Discord\"\n"
    "$H/get/updater_bootstrap --no-gui $H/app stable 2>&1 | tr '\\r' '\\n' | while read -r l; do case $l in *downloaded*%*) d=${l#*downloaded }; d=${d%%%*}; i=${l#*installed }; i=${i%%%*}; [ \"$d$i\" = \"$was\" ] && continue; was=$d$i; [ \"$i\" -gt 0 ] && t=\"unpacking it\" || t=\"downloading Discord\"; say $((3 + d * 57 / 100 + i * 39 / 100)) \"$t\";; *ailed*) echo \"$l\"; echo \"$l\" > /tmp/derr;; *) echo \"$l\";; esac; done; r=${PIPESTATUS[0]}\n"
    "a=$(ls -d $H/app/app-* 2>/dev/null | sort -V | tail -1); [ \"$r\" = 0 ] && [ -n \"$a\" ] && [ -e \"$a/Discord\" ] || fail \"Discord's installer stopped: $(tail -1 /tmp/derr | cut -c1-160)\"\n"
    "rm -rf $H/get; echo \"${a##*app-}\" > $H/version; say 100 \"starting Discord ${a##*app-}\"\n";
/* It keeps itself up to date: a new version is put beside the old one, which then starts it and ends. So the shell stays, until none of its programs is there any more. What opens an address gets
 * one here that hands it to sildenOS, for Firefox. --no-sandbox: what Chromium locks its pages up with are parts of Linux that lx.c does not have (docs/MANUAL.md says what that means). --ipc-connection-timeout: a part of it that hears nothing from the first one for 15 s gives up, and then no window ever comes;
 * on a slow PC with other work that is too short */
static const char DISCORD[] =
    "H=/home/.discord; trap : TERM; mkdir -p $H/bin $H/.config /home/downloads; a=$(ls -d $H/app/app-* 2>/dev/null | sort -V | tail -1); [ -n \"$a\" ] && [ -e \"$a/Discord\" ] || { rm -f $H/version; echo @missing; exit 0; }\n"
    "printf 'XDG_DOWNLOAD_DIR=\"/home/downloads\"\\n' > $H/.config/user-dirs.dirs; printf '#!/bin/sh\\nprintf \"@open %%s\\\\n\" \"$1\" > /dev/tty\\n' > $H/bin/xdg-open; echo \"${a##*app-}\" > $H/version; echo \"@version ${a##*app-}\"\n"
    "s=$H/.config/discord/settings.json; if ! grep -q MIN_WIDTH $s 2>/dev/null; then mkdir -p ${s%/*}; j=$(cat $s 2>/dev/null | tr -d '\\n'); j=${j#*\\{}; case $j in *:*) j=\", $j\";; *) j=\"}\";; esac; printf '{\"MIN_WIDTH\": 0, \"MIN_HEIGHT\": 0%s\\n' \"$j\" > $s.new && mv $s.new $s; fi\n"      /* half a screen can be narrower than it wants to be, and what is beyond the edge cannot be clicked */
    "dbus-daemon --session --address=unix:path=/run/user/1000/bus-discord --nofork --nosyslog --nopidfile >/dev/null 2>&1 &\n"
    "for i in 1 2 3 4 5 6 7 8 9; do [ -S /run/user/1000/bus-discord ] && [ -S /run/user/1000/pulse/native ] && break; sleep .1; done\n"
    "export XDG_SESSION_TYPE=wayland; if [ -e $H/share/silden-portal ]; then $H/share/silden-portal 2>&1 & export LD_LIBRARY_PATH=$H/share SILDEN_SHARE_SAY=1; fi\n"      /* so that it can show a screen in a call: cast.c */
    "\"$a/Discord\" --no-sandbox --no-zygote --ozone-platform=wayland --disable-gpu --ipc-connection-timeout=120 $MORE & p=$!; wait $p; r=$?\n"
    "there() { for i in /proc/[0-9]*/exe; do case $(readlink $i) in $H/app/*) return 0;; esac; done; return 1; }\n"
    "while kill -0 $p 2>/dev/null; do wait $p; r=$?; done; sleep .5; while there; do sleep .5; r=0; done; exit $r\n";
/* Steam once more, with something to do for the one that runs: that one gets it, and this one ends */
static const char SPLAY[] = "export HOME=/home/.games/steam XDG_CONFIG_HOME=/run/steam LIBGL_ALWAYS_SOFTWARE=1 STEAM_STEAMRT_RECURSION_GUARD=1 DBUS_SESSION_BUS_ADDRESS=unix:path=/run/user/1000/bus-steam DISPLAY=:0; S=$HOME/.local/share/Steam; unset WAYLAND_DISPLAY GDK_BACKEND; cd $S; LD_LIBRARY_PATH=$S/steamrt64:/run/steam/lib ./steamrt64/steam \"$1\" > /dev/null 2>&1; echo \"told Steam: $1, $?\"\n";
/* its window was closed with its own cross: then it only hides, for the calls, and starting it once more brings it out again */
static const char DSHOW[] = "a=$(ls -d /home/.discord/app/app-* 2>/dev/null | sort -V | tail -1); exec \"$a/Discord\" --no-sandbox --no-zygote --ozone-platform=wayland --disable-gpu\n";
/* Steam. Valve's list says which parts there are, with their size and SHA-256. Two small ones are enough to begin with: they are the program that fetches the rest, and keeps it up to date */
static const char SGET[] =
    "fail() { echo \"@failed $*\"; exit 1; }; say() { echo \"@progress $*\"; }; H=/home/.games/steam; S=$H/.local/share/Steam\n"
    "get() { curl -fsSL --proto \"=${FROM:+http,}https\" --connect-timeout 15 --retry 4 --retry-delay 2 --retry-all-errors \"$@\"; }\n"
    "mkdir -p $S $H/.steam || fail \"/home cannot be written to\"; from=${FROM:-https://client-update.steamstatic.com}; say 1 \"asking Valve for the newest version\"\n"
    "m=$(get $from/steam_client_steamrt64 2>/tmp/serr) || fail \"Valve's server does not answer: $(tail -1 /tmp/serr | cut -c1-120)\"\n"
    "for p in steam_steamrt_steamrt64 sdl3_steamrt_steamrt64; do\n"
    "  read -r f n h <<<\"$(tr -d '\\r' <<<\"$m\" | sed -n \"/^\\t\\\"$p\\\"\\$/,/^\\t}/s/^\\t\\t\\\"\\(file\\|size\\|sha2\\)\\\"\\t\\t\\\"\\([A-Za-z0-9._-]*\\)\\\"\\$/\\2/p\" | tr '\\n' ' ')\"\n"
    "  [[ $f == $p.zip.* && $n == +([0-9]) && ${#h} == 64 ]] || fail \"an unexpected answer from Valve\"\n"
    "  say $([ $p = steam_steamrt_steamrt64 ] && echo 5 || echo 30) \"downloading what fetches Steam ($((n / 1000000)) MB)\"; get -o $H/get.zip $from/$f 2>/tmp/serr || fail \"the download stopped: $(tail -1 /tmp/serr | cut -c1-120)\"\n"
    "  [ \"$(sha256sum $H/get.zip | cut -d' ' -f1)\" = $h ] || { rm -f $H/get.zip; fail \"the download is damaged (its checksum is wrong). Try again\"; }\n"
    "  unzip -qo $H/get.zip -d $S 2>/tmp/serr || fail \"it cannot be unpacked: $(tail -1 /tmp/serr | cut -c1-120)\"; rm -f $H/get.zip; done\n"
    "[ -e $S/steamrt64/steam ] || fail \"there is no Steam in it\"; say 100 \"starting Steam\"\n";
/* It asks for a container (bubblewrap with namespaces), which lx.c does not have, and starts without one when it is told that it is in one already. What it would have found in there are Valve's own
 * libraries, which are on the disk: of these it gets the ones that games.img and system.img do not have. 42: it has changed itself and wants to be started again. And the first time they only come while it runs, so that it cannot go on without them. xwayland-satellite is there for X11: it makes a window of its own here out of each one there */
/* steam-runtime-launch-client: in Valve's container it starts a program outside of it. Here there is no container, so the program is just started. A game comes through four helpers that are left out: a supervisor, which changes its
 * surroundings first (done here), a wrapper, reaper (a program for 32 bits, which only waits), and the entrance of another container. What was started is in /home/.games/launch.log */
static const char STEAM_RUN[] =
    "H=/home/.games/steam; S=$H/.local/share/Steam; [ -e $S/steamrt64/steam ] || { echo @missing; exit 0; }; v=$(tr -dc 'a-z0-9\\n' 2>/dev/null < $S/package/steam_client_steamrt64.manifest | sed -n 's/^version//p' | head -1); echo \"@version ${v:-new}\"\n"
    "export HOME=$H XDG_CONFIG_HOME=/run/steam LIBGL_ALWAYS_SOFTWARE=1 STEAM_STEAMRT_RECURSION_GUARD=1 DBUS_SESSION_BUS_ADDRESS=unix:path=/run/user/1000/bus-steam; unset GDK_BACKEND MOZ_ENABLE_WAYLAND\n"
    "mkdir -p /run/steam/lib /run/steam/bin /tmp/.X11-unix\n"
    "printf '#!/bin/sh\\nprintf \"@open %%s\\\\n\" \"$1\" > /dev/tty\\n' > /run/steam/bin/xdg-open; chmod +x /run/steam/bin/xdg-open; export PATH=/run/steam/bin:$PATH\n"
    "cat > /run/steam/bin/steam-runtime-launch-client <<'Y'\n"
    "#!/bin/bash\n"
    "L=/home/.games/launch.log; all=(\"$@\")\n"
    "surroundings() { local l; while IFS= read -r -d '' l; do case $l in *=*) export \"$l\";; ?*) unset \"$l\";; esac; n=$((n + 1)); done <&$1; }\n"
    "skip() { while [ $# -gt 0 ]; do case $1 in --) shift; break;; --edit-env-fd=*) surroundings ${1#*=};; esac; shift; done; rest=(\"$@\"); }\n"
    "n=0; skip \"$@\"; set -- \"${rest[@]}\"; case \"$*\" in *\"/reaper SteamLaunch\"*) ;; *) exec \"$@\";; esac\n"
    "{ date; printf '[%s] ' \"${all[@]}\"; echo; } > $L\n"
    "while :; do case ${1##*/} in\n"
    "  sh|bash) [ \"$2\" = -c ] || break; eval \"set -- $3\";;\n"
    "  steam-runtime-supervisor|steam-launch-wrapper|reaper|_v2-entry-point) shift; skip \"$@\"; set -- \"${rest[@]}\";;\n"
    "  *) break;; esac; done 2>> $L\n"
    "p=$STEAM_COMPAT_DATA_PATH/pfx; w=$p/drive_c/windows/system32/kernel32.dll; if [ -n \"$STEAM_COMPAT_DATA_PATH\" ] && [ -e \"$w\" ] && [ ! -s \"$w\" ]; then o=$STEAM_COMPAT_DATA_PATH/before-sildenOS-$(date +%s); echo \"the Windows folder is from another Linux, its links are empty here: it is made anew. drive_c/users stays, the rest is kept in $o\" >> $L; mkdir -p \"$o\" && for f in \"$p/drive_c/windows\" \"$p/drive_c/Program Files\" \"$p/drive_c/Program Files (x86)\" \"$p/drive_c/ProgramData\" \"$p/drive_c/openxr\" \"$p/drive_c/vrclient\" \"$p/dosdevices\" \"$p\"/*.reg \"$p/.update-timestamp\" \"$p/creation_sync_guard\" \"$p/../version\" \"$p/../config_info\" \"$p/../tracked_files\"; do [ ! -e \"$f\" ] || mv \"$f\" \"$o/\" 2>> $L; done; fi\n"
    "unset LD_PRELOAD; export LD_LIBRARY_PATH=; [ ! -d /home/.games/card/lib ] || export LD_LIBRARY_PATH=/home/.games/card/lib\n"
    "[ ! -e /home/.games/launch.env ] || . /home/.games/launch.env\n"
    "{ echo \"$n changes of its surroundings\"; env | grep -E \"^(STEAM_COMPAT|Steam|DISPLAY|HOME|PATH|PROTON|SDL|VK)\" | cut -c1-200; echo \"starting:\"; printf '[%s] ' \"$@\"; echo; } >> $L\n"
    "\"$@\" >> $L 2>&1; r=$?; echo \"ended with $r\" >> $L; exit $r\n"
    "Y\n"
    "chmod +x /run/steam/bin/steam-runtime-launch-client\n"
    "cat > /run/steam/in <<'X'\n"
    "unset WAYLAND_DISPLAY; export XDG_SESSION_TYPE=x11; cd $S; N=/home/.games/card; [ ! -d $N/lib ] || [ ! -e /dev/nvidiactl ] || { export VK_DRIVER_FILES=$N/nvidia.json VK_ICD_FILENAMES=$N/nvidia.json XDG_DATA_DIRS=$N/share:/usr/local/share:/usr/share SILDEN_PICTURES=1 SILDEN_PICTURES_HOW=copy SILDEN_PICTURES_HZ=$HZ; echo \"the graphics card draws for games\"; }\n"
    " rt() { ls -d steamrt64/pv-runtime/steam-runtime-steamrt/steamrt3c_platform_*/files 2>/dev/null | tail -1; }; libs() {\n"
    "rm -f /run/steam/lib/*; P=$(rt); if [ -n \"$P\" ]; then P=$PWD/$P/lib/x86_64-linux-gnu; a=()\n"
    "for f in $P/*.so*; do case ${f##*/} in ld-*|libc.so*|libc-*|libm.so*|libm-*|libpthread*|libdl*|librt*|libresolv*|libnss_*|libutil*|libanl*|libBrokenLocale*|libmvec*|libthread_db*|libnsl*) ;; *) a+=(\"$f\");; esac; done\n"
    "ln -s \"${a[@]}\" /run/steam/lib; ldconfig -n /run/steam/lib; a=(); for f in /run/steam/lib/*; do [ -e /usr/lib/x86_64-linux-gnu/${f##*/} ] && a+=(\"$f\"); done; rm -f \"${a[@]}\"; fi; n=$(ls /run/steam/lib | wc -l); [ ! -d $N/lib ] || ln -sf $N/lib/*.so* /run/steam/lib; }\n"
    "late() { was=; while sleep .3; do P=$(rt); [ -n \"$P\" ] || continue; c=$(ls $P/lib/x86_64-linux-gnu | wc -l); [ $c -gt 100 ] && [ \"$c\" = \"$was\" ] && { libs; echo \"$n of Valve's libraries, as soon as they came\"; break; }; was=$c; done; }\n"
    "while :; do libs; w=; [ $n = 0 ] && { late & w=$!; }; echo \"$n of Valve's libraries\"\n"
    "LD_LIBRARY_PATH=$S/steamrt64:/run/steam/lib ./steamrt64/steam $MORE; r=$?; [ -n \"$w\" ] && kill $w 2>/dev/null; echo \"Steam: $r\"; [ $r = 42 ] || { [ $n = 0 ] && [ $r != 0 ] && ls -d steamrt64/pv-runtime/steam-runtime-steamrt/steamrt3c_platform_*/files >/dev/null 2>&1; } || break; done\n"
    "X\n"
    "export S; dbus-daemon --session --address=$DBUS_SESSION_BUS_ADDRESS --nofork --nosyslog --nopidfile >/dev/null 2>&1 &\n"
    "trap 'echo \"closing Steam\"; DISPLAY=:0 LD_LIBRARY_PATH=$S/steamrt64:/run/steam/lib $S/steamrt64/steam -shutdown >/dev/null 2>&1' TERM; rm -f /tmp/.X0-lock /tmp/.X11-unix/X0; setsid xwayland-satellite :0 & x=$!; for i in {1..100}; do [ -S /tmp/.X11-unix/X0 ] && break; kill -0 $x 2>/dev/null || { echo \"@failed The part that shows Steam's windows did not start\"; exit 1; }; sleep .1; done\n"
    "DISPLAY=:0 /bin/bash /run/steam/in & p=$!; while kill -0 $p 2>/dev/null; do wait $p; done; kill $x; wait $x; exit 0\n";
static const char *envs_[TJ][28]; static char e_from[420], e_sums[330], e_more[420], e_hz[20]; extern int nvf_steam;
static const char *const base[] = { "TMPDIR=/tmp", "GDK_BACKEND=wayland", "MOZ_ENABLE_WAYLAND=1", "NO_AT_BRIDGE=1", "GTK_USE_PORTAL=0", "MOZ_CRASHREPORTER_DISABLE=1", "MOZ_DISABLE_AUTO_SAFE_MODE=1", "LIBGL_ALWAYS_SOFTWARE=1", "PULSE_SERVER=unix:/run/user/1000/pulse/native", "GSETTINGS_BACKEND=memory", "GVFS_DISABLE_FUSE=1", "GIO_USE_VFS=local", "XDG_RUNTIME_DIR=/run/user/1000", "XDG_SESSION_TYPE=wayland", 0 };
static const char *const homes[] = { "HOME=/home/.firefox", "HOME=/home/.discord", "HOME=/home/.games/steam", "HOME=/tmp/sound" }, *const buses[] = { "DBUS_SESSION_BUS_ADDRESS=unix:path=/run/user/1000/bus", "DBUS_SESSION_BUS_ADDRESS=unix:path=/run/user/1000/bus-discord", "DBUS_SESSION_BUS_ADDRESS=unix:path=/run/user/1000/bus-steam", "DBUS_SESSION_BUS_ADDRESS=none:" };
static int start_(int j, const char *script, const char *arg, int view) {
    int k = j == J_SOUND ? 3 : j >= J_STEAM ? 2 : j >= J_DISCORD; const char **env_ = envs_[j]; Job *q = &job[j]; char **a; int i, n = 0; free(q->path); if (q->argv) { for (i = 0; i < q->argc; i++) free(q->argv[i]); free(q->argv); } memset(q, 0, sizeof *q);
    a = calloc(6, 8); a[n++] = strdup("bash"); a[n++] = strdup("-c"); a[n++] = strdup(script); a[n++] = strdup(k == 2 ? "steam" : k == 1 ? "discord" : "firefox"); if (arg && *arg) a[n++] = strdup(arg); q->argv = a; q->argc = n; q->path = strdup("/bin/bash"); q->env = env_; q->view = k == 1 ? 5 : k == 2 ? 8 : view; q->desk = k < 3 ? k : 0; q->cols = 200; q->rows = 25; q->oflag = 5; q->cc[0] = 3; strcpy(q->cwd, k == 3 ? "/tmp" : app_[k].home); q->eof = 1;
    for (i = 0; base[i]; i++) env_[i] = base[i]; env_[i++] = homes[k]; env_[i++] = buses[k]; if (k == 1) env_[i++] = "PATH=/home/.discord/bin:/usr/local/bin:/usr/bin:/bin", env_[i++] = more__[0] ? e_more : "MORE="; if (k == 2) { extern int card_mhz; env_[i++] = more__[0] ? e_more : "MORE="; nvf_steam = exists("/home/.games/card/lib") == 2; snprintf(e_hz, sizeof e_hz, "HZ=%d", (card_mhz + 500) / 1000); env_[i++] = e_hz; if (j == J_STEAM) klog("steam: %s\n", nvf_steam ? "games may use the graphics card" : "the processor draws"); } snprintf(tz_, sizeof tz_, "TZ=%s", kbd_layout_no() ? "Europe/Oslo" : "UTC"); env_[i++] = tz_; if (from_[0]) env_[i++] = e_from; if (sums_[0]) env_[i++] = e_sums; env_[i] = 0;
    if (job_start(j)) return 1; if (k < 3) snprintf(ended, sizeof ended, "%s", q->why[0] ? q->why : "no processor thread is free"); return 0;
}
void linux_said(const char *s); int linux_view(void);
static void lines(int j) { char l[500]; int n; for (n = 0; n < 60 && lx_line(j, l, sizeof l); n++) if (l[0] == '@' && j != J_SOUND) linux_said(l + 1); else if (l[0]) klog("%s: %s\n", j == J_SOUND ? "sound" : APP.log, l); }
/* the sound: there from the first one's start until the last one has gone */
static void sound_job(void) {
    void mic_names(void); if (job[J_SOUND].state != J_FREE) mic_names();
    static u64 off; int st = job[J_SOUND].state; if (st != J_FREE) lines(J_SOUND); if (st != J_FREE && job_over(J_SOUND)) st = job[J_SOUND].state = J_FREE;
    if (any_up() || now__[3].runs) { static u64 at; if (off && st != J_FREE) return;      /* told to end a moment ago: a new one as soon as it has */ if (st == J_FREE && (off || !at || ticks_ms() - at > 5000)) off = 0, at = ticks_ms(), start_(J_SOUND, SOUND, 0, 2); return; }
    if (st == J_FREE) off = 0; else if (!off) off = ticks_ms(), job[J_SOUND].sig = 15, lx_wake(); else if (ticks_ms() - off > 2000) off = ticks_ms(), job[J_SOUND].sig = 99, lx_wake();
}
static void ev(int what, int a, int b, int c, int d) { FoxDesk *f = DESK; u32 w = f->ew; FoxEv *v = &f->ev[w % FOXEV]; if (!up || w - f->er >= FOXEV) return; v->what = what; v->a = a; v->b = b; v->c = c; v->d = d; f->ew = w + 1; lx_wake(); }
/* ---- called by the tab ---- */
/* what linux.cfg says, for tests: other servers, and more words for Discord's command line */
static void test_cfg(const char *t, const char *what, char *o, int n) { const char *a; o[0] = 0; for (a = t; a && (a = strstr(a, what)); a++) if (a == t || strchr("\n =", a[-1])) { a += strlen(what); snprintf(o, n, "%.*s", (int)strcspn_(a, o == more__ ? "\r\n" : " \r\n"), a); return; } }
static int run_(void) { return start_(installing_ ? APP.extra : APP.job, installing_ ? AT == 2 ? SGET : AT ? DGET : INSTALL : AT == 2 ? STEAM_RUN : AT ? DISCORD : START, installing_ || AT ? 0 : first_, linux_view()); }
static int fx_begin(int w, int h, const char *extra, char *why, int n) {
    char *t = read_file("/system/linux/linux.cfg", 0); int inst = strstr(extra, "install=1") != 0; ended[0] = 0; if (up) return 1; test_cfg(t, AT == 2 ? "steam_from=" : AT ? "discord_from=" : "from=", from_, sizeof from_); test_cfg(t, "sums=", sums_, sizeof sums_); test_cfg(t, AT == 2 ? "steam=" : "discord=", more__, sizeof more__); free(t); snprintf(e_from, sizeof e_from, "FROM=%s", from_); snprintf(e_sums, sizeof e_sums, "SUMS=%s", sums_); snprintf(e_more, sizeof e_more, "MORE=%s", more__);
    if (AT == 2 && exists("/system/linux/games.img") != 1) { snprintf(why, n, "/system/linux/games.img is not on this disk"); return 0; }
    if (exists("/system/linux/system.img") != 1) { snprintf(why, n, "/system/linux/system.img is not on this disk: start from the USB stick and type upgrade"); return 0; } if (!box_able(why, n)) return 0; if (sys.readonly) { snprintf(why, n, "This disk is read-only, so there is no place for %s", APP.name); return 0; }
    make_dir(APP.home); if (AT == 1 && !inst) { char from[120]; snprintf(from, sizeof from, "/system/snap/%s/src/share", sys.snapshot); remove_path("/home/.discord/share"); if (exists(from) != 2 || !copy_path(from, "/home/.discord/share")) klog("discord: what it needs to show a screen could not be written\n"); }      /* linux/share */
    if (AT == 2 && !inst) games_drives(); DESK->w = w; DESK->h = h; DESK->sw = sys.xres; DESK->sh = sys.yres; frozen = 0; asked_off = 0; off_at = off_kill = 0; drawn0 = DESK->drawn; installing_ = inst && exists(APP.there) != 1; up = 1; ev(FE_SIZE, w, h, 0, 0); linux_said("up");
    if (!run_()) { snprintf(why, n, "%s", ended); up = 0; return 0; } sound_job(); if (!installing_) first_[0] = 0; return 1;
}
u32 theme_rgb(int c); extern u32 wl_back;
static void fx_tick(void) {
    int j = installing_ ? APP.extra : APP.job, x = APP.extra; FoxClip *o = &DESK->out; if (!up) return; wl_back = theme_rgb(C_BACK); if (AT != 3) lines(APP.job), lines(x);
    if (o->n) { if (is_png(o->d, (int)o->n)) { set_clip_image(o->d, (int)o->n); } else { if (strcmp(o->d, clipboard())) set_clipboard(o->d); free(o->d); } clip_linux = clip_count; o->d = 0; o->n = 0; lx_wake(); }
    if (AT == 3) return;
    { u64 *since = &NOW.since; if (!nmore || job[x].state != J_RUNS) *since = 0; else if (!*since) *since = ticks_ms(); else if ((i64)(ticks_ms() - *since) > 5000) klog("firefox: an address waits for the one before\n"), job_say(x), *since = ticks_ms() + 60000; }
    if (nmore && !AT && !asked_off && !installing_ && DESK->windows && job[j].state == J_RUNS && (job[x].state == J_FREE || job[x].state == J_DONE)) { start_(x, "exec /home/.firefox/app/firefox --profile /home/.firefox/profile --new-tab \"$1\"", more_[0], linux_view()); memmove(more_, more_ + 1, sizeof more_ - sizeof *more_); nmore--; }
    if (nmore && AT == 1 && !asked_off && !installing_ && !DESK->windows && job[j].state == J_RUNS && (job[x].state == J_FREE || job[x].state == J_DONE)) start_(x, DSHOW, 0, 0), nmore = 0;
    if (nmore && AT == 2 && !asked_off && !installing_ && (DESK->windows || DESK->drawn != drawn0) && job[j].state == J_RUNS && (job[x].state == J_FREE || job[x].state == J_DONE)) { start_(x, SPLAY, more_[0], 0); memmove(more_, more_ + 1, sizeof more_ - sizeof *more_); nmore--; }
    if (off_at && ticks_ms() - off_at > (AT == 2 ? 20000 : 8000) && !off_kill) off_kill = ticks_ms(), job[j].sig = 99, lx_wake();
    if (!job_over(j)) return; lines(j);
    if (installing_ && job[j].code == 0 && !off_at) { installing_ = 0; job[j].state = J_FREE; if (run_()) { first_[0] = 0; return; } j = APP.job; }
    if (job[j].why[0]) snprintf(ended, sizeof ended, "%s", job[j].why); else if (job[j].code == -1000) snprintf(ended, sizeof ended, "What runs %s has crashed (log shows more)", APP.name); else if (job[j].code && !asked_off && !installing_) snprintf(ended, sizeof ended, "%s ended unexpectedly (%d)", APP.name, job[j].code); klog("%s: ended (%d)%s%s\n", APP.log, job[j].code, ended[0] ? ", " : "", ended); job[j].state = J_FREE; up = 0; installing_ = 0; nmore = 0;
}
static void fx_say(const char *s) {
    int j = installing_ ? APP.extra : APP.job; if (!up) return; if (AT == 3 && strncmp(s, "clip", 4)) { int v; if (!strcmp(s, "off\n")) for (v = 0; v < VIEWS; v++) ev(FE_CLOSE, v, 0, 0, 0); return; } if (!strncmp(s, "open ", 5)) { char *to = AT != 2 && job[J_FOX].state != J_RUNS && !first_[0] ? first_ : nmore < 6 ? more_[nmore++] : 0; if (to) snprintf(to, 400, "%.*s", (int)strcspn_(s + 5, "\n"), s + 5); else klog("%s: too many addresses at once\n", APP.log); }
    else if (!strncmp(s, "clip", 4)) { int n; const u8 *d = clip_image(&n); FoxClip *c = &DESK->in; if (c->n) return; if (d) { snprintf(c->mime, 40, "image/png"); if (!(c->d = malloc(n))) return; memcpy(c->d, d, n); c->n = n; } else if (*clipboard()) { snprintf(c->mime, 40, "text/plain;charset=utf-8"); c->d = strdup(clipboard()); c->n = (u32)strlen(clipboard()); } else return; ev(FE_CLIP, 0, 0, 0, 0); }
    else if (!strncmp(s, "show", 4)) nmore = AT == 1 && !DESK->windows;
    else if (!strcmp(s, "off\n")) { asked_off = 1; off_at = ticks_ms(); job[j].sig = 15; lx_wake(); }
    else if (!strncmp(s, "report", 6)) { extern void lx_report(int show); extern int linux_asked(void); if (job[APP.extra].state == J_RUNS) job_say(APP.extra); klog("%s: %d addresses wait, %d windows\n", APP.log, nmore, DESK->windows); lx_report(linux_asked()); linux_said("report end"); }
}
/* as from a keyboard and a tablet: Linux's numbers */
static void fx_input(int dev, int type, int code, int val) {
    struct Now *q = &NOW; if (!up) return; if (type == 1 && code == 125) q->zooms = val;
#define MOVED if (q->moved) ev(FE_MOVE, q->x, q->y, q->dx, q->dy), q->moved = q->dx = q->dy = 0
    if (type == 1) { if (code >= 0x110) { MOVED; ev(FE_BUTTON, code, val, 0, 0); } else ev(FE_KEY, code, val, 0, 0); }
    else if (type == 3) { FoxPic *p = DESK->pic; if (!p) return; if (code == 0) q->x = (int)(((i64)val * (p->w - 1) + 16383) / 32767); else q->y = (int)(((i64)val * (p->h - 1) + 16383) / 32767); q->moved = 1; }
    else if (type == 2 && code == 11) { MOVED; ev(FE_WHEEL, -val, q->zooms ? 2 : val % 120 != 0, 0, 0); }      /* 2: as from a wheel with very small notches. Firefox does not zoom with two fingers that scroll */
    else if (type == 0) MOVED;
#undef MOVED
}
static int fx_screen(int *w, int *h) { FoxPic *p = DESK->pic; if (!up || !p || (!DESK->windows && !p->px)) { *w = *h = 0; return 0; } *w = p->v[0].w; *h = p->v[0].h; return 1; }
static u32 *vrow_(int i, int v, int y, int *w) { FoxPic *p = fox_[i].pic; if (!now__[i].runs || !p || !p->px || (v && !p->v[v].on) || y < 0 || y >= p->v[v].h) return 0; *w = p->v[v].w; return p->px + (u64)(p->v[v].y + y) * p->w; } static u32 *row_(int i, int y) { int w; return vrow_(i, 0, y, &w); }
static int fx_news(int *y0, int *y1) { int r = 0; FoxDesk *f = DESK; if (!up || f->y0 >= f->y1) return 0; while (xchg_(&fox_lock, 1)) pause_(); if (f->y0 < f->y1) *y0 = f->y0, *y1 = f->y1, r = 1; f->y0 = f->y1 = 0; xchg_(&fox_lock, 0); return r; }
int web_windows(void) { return DESK->windows; }
/* the way of the hand, in 1/256 pixels, for the next movement; and whether a program holds the pointer (fox.h) */
void web_way(int dx, int dy) { if (fx()) NOW.dx += dx, NOW.dy += dy; } int web_held(void) { return fx() ? DESK->held & 3 : 0; } int web_bare(void) { return fx() && (DESK->held & 4 || (DESK->held & 3) == 1); }
/* how many windows programs from terminals have. Their place is there from the start, so that they can connect; its picture is small until a window is shown */
int web_programs(void) { FoxDesk *f = &fox_[3]; struct Now *q = &now__[3]; if (!f->w) f->w = 1280, f->h = 720; f->sw = sys.xres; f->sh = sys.yres; if (!q->runs && f->windows) memset(q, 0, sizeof *q), q->drawn = f->drawn, q->runs = 1; else if (!f->windows) q->runs = 0; return f->windows; }
int web_title(char *o, int n) { static u32 seen[DESKS]; if (PC || DESK->titles == seen[AT]) return 0; while (xchg_(&fox_lock, 1)) pause_(); seen[AT] = DESK->titles; snprintf(o, n, "%s", DESK->title); xchg_(&fox_lock, 0); return 1; }      /* 1: the window in front has another title now */
/* ---- one or the other ---- */
int vm_row_(int); u32 *vm_row(int y); int vm_screen(int *w, int *h), vm_news(int *a, int *b), linux_begin(int w, int h, const char *extra, char *why, int n), vm_able(char *why, int n), vm_running(void), vm_frozen(void), linux_memory(void), vm_load(u64 *ms); const char *linux_ended(void); void vm_painted(int seen), vm_resize(int w, int h), vm_size_tick(void), vm_say(const char *s), vm_halt(void), vm_goodbye(void), vm_freeze(int on), vm_link(int on), vm_rest(int ms), linux_quit(void), vm_input(int dev, int type, int code, int val); extern int vm_every; extern u32 vm_frames; extern u64 vm_rx, lxnet_in;
static int fx(void) { return !PC && up; } static int vm_(void) { return !(steam_on && steam_direct) && steam_on == seat_; }      /* whom it goes to; neither: nothing runs there */
int web_direct(void) { return seat_ >= 2 || (seat_ == 1 ? steam_direct : direct); } int web_how(int d) { if (now__[0].runs || (vm_running() && !VM_FOR)) return 0; direct = d; return 1; }
int web_on_(int k) { return k == 3 ? now__[3].runs : k == 1 ? steam_direct ? now__[2].runs : steam_on && vm_running() : k == 2 ? now__[1].runs : now__[0].runs || (!VM_FOR && vm_running()); } int web_on(void) { return web_on_(seat_); } int web_running(void) { return any_up() || vm_running(); }
static int any_awake(void) { int i; for (i = 0; i < APPS; i++) if (now__[i].runs && !now__[i].rests) return 1; return 0; }
int web_still(void) { return fx() ? frozen : vm_() && vm_frozen(); } int web_awake(void) { return any_awake() || (vm_running() && !vm_frozen()); }
static const char taken[] = "Steam runs just now, and Firefox is set to run in a virtual machine, which only one can have (browser how direct changes that)";
int web_able(char *why, int n) { if (web_direct()) return box_able(why, n); if (!vm_()) { snprintf(why, n, "%s", taken); return 0; } return vm_able(why, n); }
int web_begin(int w, int h, const char *x, char *why, int n) { if (web_direct()) return fx_begin(w, h, x, why, n); if (!vm_()) { snprintf(why, n, "%s", taken); return 0; } return linux_begin(w, h, x, why, n); }
const char *web_ended(void) { return web_direct() ? ended : linux_ended(); } void web_say(const char *s) { if (fx()) fx_say(s); else if (vm_()) vm_say(s); }
void web_input(int dev, int t, int c, int v) { if (fx()) fx_input(dev, t, c, v); else if (vm_()) vm_input(dev, t, c, v); } void web_input_to(int k, int dev, int t, int c, int v) { int w = seat_; seat_ = k; web_input(dev, t, c, v); seat_ = w; }
int web_screen(int *w, int *h) { return fx() ? fx_screen(w, h) : vm_() && vm_screen(w, h); } u32 *web_row(int y) { return fx() ? row_(AT, y) : vm_() ? vm_row(y) : 0; } int web_news(int *a, int *b) { return fx() ? fx_news(a, b) : vm_() && vm_news(a, b); }
u32 *fox_row(int y) { return now__[0].runs ? row_(0, y) : VM_FOR ? 0 : vm_row(y); } u32 *seat_row(int id, int y, int *w) { int k = id % 4, v = id / 4, h; if (k == 1 && !steam_direct) return v || !steam_on || !vm_screen(w, &h) ? 0 : vm_row(y); return vrow_(NR(k), v, y, w); }      /* for screen.c, on any thread */
void fm_shown(void); void web_painted(int seen) { if (fx()) { if (!AT) fm_shown(); } else if (vm_()) vm_painted(seen); } void web_link(int on) { if (fx()) lx_wake(); else if (vm_()) vm_link(on); }
void web_size_tick(void) { if (!seat_) { snd_main(1); sound_job(); lx_idle(); } if (fx()) fx_tick(); else if (vm_()) vm_size_tick(); }
int fox_wide(void) { int w = 0, h; FoxPic *p = fox_[0].pic; if (now__[0].runs) return p ? p->v[0].w : 0; return VM_FOR || !vm_screen(&w, &h) ? 0 : w; }
/* While the mouse holds the edge of a window, its program follows all the time; the one in the virtual machine only when it is let go. What comes too early is asked for again (web_late) */
int tiles_grabbed(void); int web_late(void) { if (!NOW.late || ticks_ms() < NOW.late) return 0; NOW.late = 0; return 1; }
void web_resize(int v, int w, int h) { u64 t = ticks_ms(), by = tiles_grabbed() ? 80 : 200; FoxPic *p; if (!fx()) { if (vm_() && !v && !tiles_grabbed()) vm_resize(w, h); return; } if ((p = DESK->pic) && p->v[v].w == w && p->v[v].h == h) return; if (t - NOW.sized[v] < by) { NOW.late = NOW.sized[v] + by; return; } NOW.sized[v] = t; if (!v) DESK->w = w, DESK->h = h; ev(FE_SIZE, w, h, v, 0); }
/* the windows of a program (wl.h: views). whole: the picture with all of them. front: this one gets the keys; first: the first one has gone, and this one takes its place */
int web_view(int v, int *y, int *w, int *h) { FoxPic *p = DESK->pic; *y = *w = *h = 0; if (!fx()) return !v && web_screen(w, h); if (!p) return 0; *y = p->v[v].y; *w = p->v[v].w; *h = p->v[v].h; return p->v[v].on; }
void web_whole(int *w, int *h) { FoxPic *p = DESK->pic; if (fx() && p) *w = p->w, *h = p->h; else web_screen(w, h); }
int web_name(int v, char *o, int n) { o[0] = 0; if (!fx()) return 0; while (xchg_(&fox_lock, 1)) pause_(); snprintf(o, n, "%s", DESK->names[v]); xchg_(&fox_lock, 0); return o[0] != 0; } u32 web_names(void) { return fx() ? DESK->titles : 0; }
void web_front(int k, int v) { int w = seat_; seat_ = k; if (fx()) ev(FE_FRONT, v, 0, 0, 0); seat_ = w; } void web_close(int v) { if (fx()) ev(FE_CLOSE, v, 0, 0, 0); } void web_end(int v) { if (fx()) ev(FE_CLOSE, v, 1, 0, 0); }      /* end: without asking, for a game that does not listen any more */ void web_first(int v) { if (fx()) ev(FE_FIRST, v, 0, 0, 0); }
/* a game out of Steam (wl.h: game), and how large it shall draw when it has the whole screen */
int web_game(int v) { return fx() && DESK->games[v]; } void web_game_size(int v, int w, int h) { if (fx()) ev(FE_GAME, v, w, h, 0); }
static void fx_freeze(int on) { frozen = on; DESK->every = on ? 1000000 : 16667; lx_wake(); }
void web_freeze(int on) { if (fx()) fx_freeze(on); else if (vm_()) vm_freeze(on); }
/* each of them, whatever seat it is */
static void apps_(void (*f)(void)) { int i, w; for (i = 0; i < APPS; i++) { if (!HAS(app_[i].seat)) continue; w = web_seat(app_[i].seat); f(); web_seat(w); } }
/* all of them for a moment, for screen.c */
static void hold_(void) { if (up && !frozen) still_ |= 1 << AT, fx_freeze(1); } static void unhold_(void) { if (still_ >> AT & 1 && up) fx_freeze(0); }
void web_pause(int on) { if (on) { still_ = (vm_running() && !vm_frozen()) << 7; apps_(hold_); if (still_ & 128) vm_freeze(1); return; } apps_(unhold_); if (still_ & 128) vm_freeze(0); still_ = 0; }
void web_every(int us) { if (vm_()) vm_every = us; if (!PC && !frozen) DESK->every = us; } u32 web_frames(void) { return fx() ? DESK->drawn - drawn0 : vm_() ? vm_frames : 0; } u32 web_pictures(void) { return fox_[0].drawn + fox_[1].drawn + fox_[2].drawn + fox_[3].drawn + vm_frames; } u64 web_rx(void) { return fx() ? lxnet_in : vm_() ? vm_rx : 0; }
static void fx_halt(void) { u64 t = ticks_ms(); if (!up || AT == 3) return; asked_off = 1; while (up && ticks_ms() - t < 5000) { job[APP.job].sig = job[APP.extra].sig = 99; lx_wake(); smp_serve(); fx_tick(); lxnet_pump(); BS->Stall(500); } lx_disk(1); }
static void fx_goodbye(void) { u64 t = ticks_ms(); int said = 0; if (!up || AT == 3) return; if (installing_ || !DESK->windows) { fx_halt(); return; } fx_freeze(0); set_status(C_TEXT, "%s is being closed ...", APP.name); redraw(); asked_off = 1; linux_quit(); while (up && ticks_ms() - t < 14000) { smp_serve(); fx_tick(); lxnet_pump(); if (!said && ticks_ms() - t > 5000) said = 1, fx_say("off\n"); BS->Stall(500); } if (up) fx_halt(); lx_disk(1); set_status(C_TEXT, "Ready"); }
static void quiet(void) { u64 t = ticks_ms(); while (!any_up() && job[J_SOUND].state != J_FREE && ticks_ms() - t < 3000) { job[J_SOUND].sig = 99; lx_wake(); smp_serve(); if (job_over(J_SOUND)) job[J_SOUND].state = J_FREE; BS->Stall(500); } }      /* and what makes the sound, so that nothing is at work any more */
static void vm_bye(void) { int w = web_seat(VM_FOR); vm_goodbye(); web_seat(w); }
void seat_halt(void) { if (!PC) fx_halt(); if (vm_()) vm_halt(); } void seat_goodbye(void) { if (!PC) fx_goodbye(); if (vm_()) vm_bye(); }      /* only the one whose turn it is */
void web_halt(void) { apps_(fx_halt); quiet(); vm_halt(); } void web_goodbye(void) { apps_(fx_goodbye); quiet(); vm_bye(); }                  /* everything */
int lx_memory(int desk), lx_load(int desk, u64 *ms); int web_memory(int k) { return HAS(k) && now__[NR(k)].runs ? lx_memory(NR(k)) : VM_FOR == k ? linux_memory() : 0; } int web_load(int k, u64 *ms) { return HAS(k) && now__[NR(k)].runs ? lx_load(NR(k), ms) : vm_load(ms); } int web_stands(int k) { return HAS(k) && now__[NR(k)].runs ? now__[NR(k)].rests : vm_frozen(); }
/* the main core has nothing to do for so long: until a helper wants something. vm_rest() wakes up for programs as well */
void vm_doze(volatile u32 *p, u32 seen); void cpuid2(u32 leaf, u32 sub, u32 *out);
void web_rest(int ms) { static int can = -1; static u32 seen; u32 c[4]; u64 end; if (vm_running() && !vm_frozen()) { if (lx_work == seen) vm_rest(ms); seen = lx_work; return; } end = rdtsc_() + tsc_ms() * ms; if (can < 0) { cpuid2(1, 0, c); can = (c[2] >> 3 & 1) && !(c[2] >> 31); } while (rdtsc_() < end) { int smp_asked(void); void smp_serve_more(void); if (smp_asked()) { smp_serve_more(); seen = lx_work; continue; }      /* a question about a file is answered here, at once: it used to wait for a whole round of the loop, a third of a millisecond, and a program that makes a thousand files asks thousands of them */
        if (lx_work != seen) break; if (can && rdtsc_() + tsc_ms() < end) vm_doze(&lx_work, seen); else BS->Stall(50); } seen = lx_work; }
