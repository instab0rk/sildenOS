# sildenOS manual

Everything in detail. The short version is the [README](../README.md).

## Start from the source

    tools/deps.sh          # install packages (Arch)
    ./build.sh             # -> build/sildenOS.iso
    ./run.sh               # QEMU: virtual USB stick + empty NVMe disk. Type "install", then "poweroff"
    ./run.sh disk          # QEMU: start what you installed
    sudo tools/write-usb.sh /dev/sdX

`run.sh` options: `cd`, `reset`, `--res 2560x1440`, `--sata`, `--mem 2048`, `--serial`, `--build`,
`--net card|usb|off` (usb imitates a phone), `--lid` (adds a pretend laptop lid for testing sleep), `--kbd ps2` (keyboard like a laptop's built-in one),
`--mouse usb|usb-only|tablet` (the default is the emulator's PS/2 mouse), `--acpi file.aml` (extra firmware tables,
such as a pretend battery), `--full` (the virtual USB stick starts everything instead of the installer; only the tests need that).

Without Firefox `tools/linux-image.sh` is not needed; with it, it comes before `./build.sh`.

| Folder | What is in it |
|---|---|
| `src` | the system itself, which is `/src` on the PC: `kernel`, `boot`, `lib`, `web` (the page engine), `live` (the interface, changed while it runs), `config`, `lang` (Python, JavaScript, Lua); `vendor` is what comes from others |
| `programs` | the programs, `/home/programs` on the PC: a folder for each, and `built-in` for the small ones (`matrix`, `clock`, `plasma`, `hi`, `snake`, `life`, `stars`) |
| `assets` | fonts and Wi-Fi firmware |
| `linux` | the programs and libraries that Firefox needs, and the small Linux for the virtual machine |
| `tests` | `host` runs on your computer, `vm` in a virtual PC; `data` is used by both |
| `tools` | packages, USB stick, releases |
| `docs` | the manual |

## On a real PC

1. Firmware setup: UEFI mode, **Secure Boot off**.
2. Start from the USB stick (F8, F11, F12 or Esc on most boards). It shows the installer's menu, and changes nothing by itself.
   Ventoy works too (normal mode). It shows the ISO as a disc, which starts a small copy without
   Linux; installing and upgrading fetch Linux and Firefox's programs from the complete copy in the same ISO (`src/kernel/medium.c`,
   `tests/vm/disc.py`).
3. Choose with the arrow keys and Enter, or with the letter in front:

| | |
|---|---|
| **Install** | puts sildenOS on the disk you pick, which is **erased**; you must type `ERASE` |
| **Upgrade** | gives an installed sildenOS the version of the stick; files, settings and snapshots stay |
| **Repair the start** | writes the boot manager again, puts sildenOS back in the firmware's list, and asks which snapshot should start |
| **Forgotten password** | removes it; the next start asks for a new one |
| **Hardware**, **Keyboard** | what is in the PC; Norwegian or US keys |
| **Command line** | the same as commands: `disks`, `install`, `upgrade`, `repair`, `forgot`; `setup` goes back to the menu |

A start from the USB stick or disc image (also through Ventoy) is **the installer**: only the screen, the disks and
the keyboard (through the firmware's own driver) run. No live programs, no network, no touchpad, mouse, Wi-Fi, lid,
battery or other firmware (ACPI) code, so nothing in the laptop's own hardware can get in the way of installing.
After installing, upgrading or removing a password the menu comes back by itself, with **Restart** chosen. Everything starts on the installed system. The image is recognised by `/system/installer`, which `install` does not
copy. The menu is `src/kernel/setup.c`.

## Editing the system from inside

| Where | What happens when you press Ctrl+S |
|---|---|
| `/src/live/*.wren` | run at once: commands, tabs, the whole interface (`ui.wren`), files, browser |
| `/src/live/*.c` | compiled and applied at once (C still works) |
| `/home/programs/built-in/*` | the same, for the small programs: `hi.wren`, `matrix.wren`, `clock.wren`, `plasma.c` (the example in C). They are not part of the snapshots |
| `/src/config/themes.wren` | themes reload at once (also: `E` in SETTINGS, in the SYSTEM tab, which is always the last one) |
| `/src/kernel`, `/src/lib`, `/src/vendor/tcc` | saved; `build` rebuilds the kernel, `reboot` starts it |

`build [note]` saves everything as the next snapshot: `update1`, `update2`, ...
A live file that does not compile or crashes never replaces the version that works.

### The config file

`config` opens `/home/config/sildenOS.conf`. Everything that can be changed is in it as a note; take the `#` away in front of a line to use it. It counts when it is
saved, and at every start. Updates and `rollback` leave it alone, and it can be copied to another PC.

```
[keys]
search = Start+J, Alt+Space       # another key, or several
power = none                      # no key at all
Start+X = matrix                  # a key for a command
Start+Y = calendar                # one more key for something that has a name

[editor keys]
save = Ctrl+E

[appearance]
theme = mine
text size = 24

[mouse]
pointer speed = 15

[theme mine]                      # a theme of your own: only what differs
based on = blue
text = #40ff80

[start]
run = clock                       # when the PC has started
```

A key is made of `Start`, `Ctrl`, `Alt`, `Shift` and a letter, digit, sign, `F1` to `F12`, `Enter`, `Space`, `Tab`, `Esc`, `Backspace`, `Plus`, `Minus`, `Comma`, `Up`, `Down`, `Left`,
`Right`, `Home`, `End`, `PgUp`, `PgDn`, `Insert`, `Delete`, `Print`, `VolumeUp`, `VolumeDown` or `Mute`. While Firefox is in front, only those with Start and the F keys reach sildenOS.

| Command | |
|---|---|
| `config` | opens the file |
| `config check` | what is wrong in it, with the line, and what this PC does not have |
| `config keys` | everything that has a key, and which one it is now |
| `config new` | makes the file again as it came; the old one is `sildenOS.conf.old` |

A setting that is in the file and is changed in SETTINGS, with a command or with a key is changed in the file too. What is not in the file is kept as before, in `/system`.
The file is read by `/src/live/config.wren`; the keys are in `src/kernel/keys.c`, and the list of settings is `/src/config/settings.wren`. Test: `tests/vm/config.py`.

### The editor

`F3`, or `edit <file>`. Esc goes to the list of files on the left, Enter opens one. Up to twelve files stay open; their names are at the top, with a star when there
are changes that are not saved.

| | |
|---|---|
| Ctrl+Tab, Ctrl+Shift+Tab | the next open file, the one before (also Alt+Right, Alt+Left) |
| Ctrl+W, Ctrl+N, Ctrl+Q | closes the file, makes a new one, reads it again without your changes |
| Ctrl+B | one more file beside this one, up to three; after that only this one again. Alt+Left and Alt+Right go from one to the other |
| Ctrl+F | finds while you type; Up and Down go through the places, Enter goes there, Ctrl+F Enter to the next one |
| Ctrl+H | replaces: Y this one, N the next one, A all the rest, Esc stops. One Ctrl+Z takes back all of it |
| Ctrl+Z, Ctrl+Y | takes back the last change, does it again |
| Ctrl+/ | makes the marked lines a comment, or the opposite (also Ctrl+7 and Ctrl+', which are easier on a Norwegian keyboard) |
| Tab | after the beginning of a word: writes the rest. When several fit, a list opens: arrows and Tab or Enter, or a click; Esc closes it. Otherwise, and right after completing: four spaces |
| Tab, Shift+Tab | moves marked lines to the right, to the left |
| Alt+Up, Alt+Down, Ctrl+D | moves the line or the marked lines, writes them twice |
| Ctrl+G, Ctrl+R, Ctrl+S | goes to a line, runs the program, saves and applies |

Finding does not care about capital letters, unless there is one in what you look for. The colors for code are made from the theme in `code_colors()`
(`src/kernel/screen.c`); what gets which color is in `paint()` in `src/kernel/editor.c`. Test: `tests/vm/editor.py`.

### Wren

Programs, the interface and the themes are written in [Wren](https://wren.io), a small class-based language.
Everything the system offers is in `/src/kernel/silden.wren` (Screen, Term, File, Web, Page, Html, Commands, Tabs,
Interface, Session, Themes). The smallest program is `/home/programs/built-in/hi.wren`; `run file.wren` runs one once,
`modules` lists what is loaded. Every file runs in its own Wren VM: an error or Ctrl+C stops that file only.
Wren wants one definition per line inside a class and a line break after `{` when a block has several statements.

The windows on top of everything are Wren too: the menus of the top bar and the power window (`menus.wren`), SETTINGS, quick settings and the screens
(`settings.wren`), the calendar, the search and Bluetooth. `src/kernel/windows.c` opens them, gives them the keys, and has what they need from the drivers.
A window of your own, in a file in `/src/live`, or in a program:

```wren
import "silden" for Windows, Window, Commands, Screen, Color, Sys

class Hello is Window {
  construct new() { super() }
  draw(view) {
    var r = frame((Screen.cols - 40) / 2, 8, 40, 5, "HELLO")
    Screen.text(r.x + 2, r.y + 2, Color.hi, Color.node, "Press G for a greeting, Esc to close")
  }
  key(k) {                                  // true: it used the key. Esc and a click beside it close it otherwise
    if (k.char != "g") return false
    Sys.status(Color.ok, "Hello!")
    return true
  }
}
Windows.add("hello", Hello.new())
Commands.add("greet", "a window that says hello") {|args| Windows.open("hello") }
```

## Programs in your language

| Language | Files | Line by line | A program to begin with |
|---|---|---|---|
| Python (MicroPython 1.26) | `.py` | `python` | `programs new Name python` |
| JavaScript (QuickJS-ng, ES2023) | `.js` | `javascript` | `programs new Name javascript` |
| Lua 5.5 | `.lua` | `lua` | `programs new Name lua` |
| C (TinyCC) | `.c` | | `programs new Name c` |
| Wren | `.wren` | | `programs new Name` |

`run file.py one two` starts a program with two arguments, Ctrl+R in the editor starts what you are writing, without saving. An error is shown with its file and line; `fix` opens it there.
Ctrl+C ends a program that does not end by itself. They all run directly in sildenOS, one at a time in the terminal. Python programs have up to 128 MB of memory, the others as much as there is.
Only Wren programs have a tab of their own and go on in the background.

**The module `silden`** is the same in Python, JavaScript and Lua. `languages functions` lists all of it, `help("text")` in a program or line by line shows one:

```python
import silden                                       # Lua: local silden = require("silden")
                                                    # JavaScript: import silden, { text, key } from "silden"
w, h = silden.size()                                # columns and rows. JavaScript: const [w, h] = silden.size()
silden.clear()
silden.box(2, 1, 30, 5, "HELLO", "accent")
silden.text(4, 3, "Press a key", color="bright")
silden.show()                                       # everything since the last time
print(silden.key())                                 # "a", "enter", "up", "ctrl+s", "click" ...
```

- Colors are those of the theme: `background window text dim lines light accent second good faint bad bright chosen`.
- `canvas(w, h)` starts a picture made of dots, as large as it fits; `dot`, `line` and `area` draw in it with colors like `0xffb000`, `paint()` shows it.
- `get(address)` gets a page or file from the web, `run(command)` does anything the terminal can, `output(command)` gives what it wrote, `ask(question)` lets a line be typed.
- A function that has nothing to give (a file that is not there) gives `None`, `null` or `nil`; what cannot be done is an error that can be caught.

**Python** has `os`, `sys`, `json`, `re`, `math`, `random`, `time`, `datetime`, `itertools`, `functools`, `collections`, `struct`, `hashlib`, `heapq`, `statistics`, `copy`, `string`, and `get` and `post` of `requests`.
It is MicroPython: threads, `asyncio`, `dataclasses`, tkinter and packages with C in them (numpy) are not there. Modules written only in Python can work: put them beside the program, or in `/home/programs/lib` for all programs.
**JavaScript** has `console`, `print`, `prompt`, `args`, `exit(n)`, timers, `fetch`, `import` and `await`; it is not Node.js, so there is no `require("fs")`.
**Lua** has all its own libraries; `io` and `os` are written in `src/lang/lib.lua`. **C** has `silden.h` (`/src/kernel/silden.h`) and a small standard library.

The code is in `src/lang`: one more function for all three languages is one more line in the table at the end of `api.c`. The engines are in `src/vendor`; `tools/micropython.sh` makes MicroPython's tables
again when `mpconfigport.h` has changed. The real Python, gcc and g++ come with `tools install` (below). Test: `tests/vm/languages.py`.

## Claude Code

Claude Code is a program by Anthropic; you need an account there. It is not part of sildenOS, and runs directly on it like other programs for Linux (below), which come with Firefox.

| | |
|---|---|
| `claude folder /home/projects/name` | where `claude` starts, unless you are in another folder below `/home`. Without it that is `/home/projects`; `claude folder` alone says what it is. Never `/home` itself: Claude Code asks there at every start whether it can be trusted. A chat that is open moves with `/cd` and the folder, typed in the chat |
| `claude connect` | fetches it the first time (170 MB, checksum compared), signs you in, and makes this PC one that can be chosen on claude.ai/code, with the folder `/home/projects`. As soon as it is connected the terminal is free again and it goes on in the background, **also after every start** |
| `claude disconnect` | ends that, and it does not come back by itself |
| `/proc/sildenos/load` | how busy the processor is, memory, temperatures and the NVIDIA card, once a second; `/proc/stat` and `/proc/loadavg` have the processor as `top` wants it |
| `/proc/sildenos/active` | a file for programs in a terminal: `local` or `remote` written to it shows "Claude active" in the top bar for a minute, `off` ends that. In Claude Code, Shift+Enter is a new line |
| `claude boot on`, `off` | Claude Code opens with the PC, in the first terminal, and goes on with the last chat of the folder it starts in (`claude --continue`). Also SETTINGS, Startup programs. It waits for the network, half a minute at most; a command typed before that stops it. After a start that did not end properly it is left out once. `claude boot now` does the same at once |
| `claude build on`, `off` | Claude Code in a terminal may build sildenOS from files in /home, which makes a snapshot, and ask for a restart: 10 seconds to see, any key stops it. It writes to `/proc/sildenos/ask` and reads `/proc/sildenos/answer` (`src/kernel/ask.c`) The build goes on in the background; a restart, `build`, `rollback` and `snap delete` wait for it |
| `claude status`, `claude window` | how it is: connected and since when, or what is wrong. The window (also SETTINGS, Programs, or the search) has buttons for the rest |
| `hello`, `hello on`, `off` | the herring and what PC this is; off: new terminals begin empty |
| `claude web` | opens claude.ai/code in Firefox |
| `claude` | Claude Code itself in this terminal, with its own screen |
| `claude -p "question"` | one answer in the terminal |
| `claude install` | fetches the newest version |
| `claude auth logout` | signs out |

- **Signing in**: highlight the address, Ctrl+C, open it in Firefox. Copy the code from there, click on the terminal, Ctrl+V, Enter.
- **Staying connected**: it starts once you have signed in to sildenOS and the network is there, so not before the password after a power cut; locking the PC later does not end it. When the connection drops or Claude Code ends, it is tried again, at first after seconds, later every five minutes. When you are signed out it stops, and says so. Ctrl+C before it is connected stops it. `/system/claude.cfg` remembers that it is wanted.
- **What it can do**: read and change everything in `/home`, and run the image's Linux tools. It cannot reach `/system`, sildenOS' own commands or the screen.
- **The log**: it can read what sildenOS says, but not change it: `/proc/sildenos/log` (this start), `last` (the one before), `crash` (the last that did not end properly) and `wifi`. So from claude.ai/code it can find out what went wrong on this PC, also after a restart. The first `claude connect` writes that into `/home/projects/CLAUDE.md`. Every program for Linux you start in a terminal can read them; Firefox and web pages cannot.
- With `tools install` it has git, a compiler and Python too (below).
- The PC must stay awake while it is used from afar. The program is in `/home/.claude-code`, the sign-in in `/home/.claude`. Code: `src/kernel/claude.c`; tests: `tests/vm/claude.py`, and with a stand-in for it `tests/vm/claudestay.py`.

## Programs made for Linux

`run <file>` also starts programs that were made for Linux on 64-bit PCs, from `/home` or `/programs`. There is no Linux in between and no pretended PC: the program's
code runs directly on the processor, and what it asks Linux for is answered by sildenOS itself. So it starts at once, and Intel processors can do it too.

| | |
|---|---|
| `run /home/tool --help` | a program of your own, or a script that begins with `#!`; Ctrl+C stops it, Ctrl+C five times ends it whatever it does |
| `lx` | a shell, bash; `exit` leaves it |
| `lx sort /home/list.txt` | one command from the image |
| `lx -t <command>` | writes every call it makes into the log, to see what is missing |

- **What it can reach**: `/home` to read and write, `/programs` to read. `/tmp`, `/run` and `/dev/shm` are in memory and gone when it ends. All the rest (`/usr`, `/etc`, the
  libraries) is the read-only image that comes with Firefox, `/system/linux/system.img`. Without that image only programs that need no libraries work (static ones).
- **What it cannot reach**: the memory of sildenOS, the hardware, other files. It runs at the processor's lowest level with page tables of its own, in which nothing else exists.
- **The network** is there: programs can connect to others (TCP) and look up names. Nobody can connect to them from outside. What they do goes through sildenOS' own network and firewall.
- **The terminal** understands what programs for Linux write to move about in it: the cursor, erasing, parts that scroll, and a screen of their own, after which the text before comes back (`vt.h`, `vtseq.h`; `tests/host/vt_test.py` compares it with another terminal). Colors become the nearest ones of the theme. The image has no descriptions of terminals (terminfo), so `TERM` is `dumb`; a program that draws without them can be told with `TERM=xterm-256color`. The mouse is not passed on, only the wheel, as arrow keys. A program that asks for the mouse gets the wheel (`tests/host/wheel_test.sh`), no clicks yet; one that fills the terminal without asking gets the arrow keys for it.
- **Not yet**: windows of programs other than Firefox and Discord.
- **Hard and symbolic links** exist only in `/tmp` and the other places in memory, and every file in `/home` counts as one that can be run. git notices that by itself.
- **Ctrl+V** gives the clipboard to the program that runs. A picture goes to Claude Code from memory: it gets the key and asks `wl-paste`, which `claude` brings along and which reads `/proc/sildenos/clipboard`. That file is there only for the program in which Ctrl+V was pressed, for 20 seconds. No file is written; Claude Code keeps the picture in its own record of the chat. Other programs take only letters.
- **How it is made**: `box.c` (the space, and the way in and out of it), `lx.c` (processes, signals and the calls), `lxfs.c` (files), `lxsock.c` (sockets), `vdso.c` (the clock, which programs read without
  asking), `sqfs.c` and `zstd.c` (the image). Up to eight processor threads run what is ready to run, those that need little first, and sleep when nothing is. What Firefox changes in its folder goes through a queue (`lxfs.c`) that the main core empties when it has time, so that nobody waits for the disk. `tests/vm/lx.py` and `tests/vm/lxhard.py` test it.

## All cores, with hyperthreading

sildenOS uses every thread of the processor. The first one, the main core, runs the screen, keyboard, files, network and
your programs; the others are helpers that wait for work. Two threads on one core share its speed, so work goes to
cores that are free first, then to the second threads, and last to the thread next to the main core.

| Command | |
|---|---|
| `cores` | which threads there are and how busy each one is |
| `cores test` | the same calculation on one thread, one thread per core, and all threads |
| `cores all` / `cores cores` / `cores off` | every thread (default) / one thread per core, no hyperthreading / only the main core |

What uses it now: the lid, battery, temperature and fan are asked on a helper, so the pointer and the keyboard never
wait for the laptop's slow answers; `plasma` and `fan test`; and whatever you write:

```c
parallel(row, &job, 400);              /* C: row(&job, 0) ... row(&job, 399) on all threads, back when all are done */
int id = spawn(work, arg);             /* work(arg) on another thread; task_done(id), task_join(id), task_stop(id) */
```
```wren
var t = Task.run("return arg * 2", 21)   // Wren: runs on another thread in its own VM; t.done, t.result, t.stop()
Task.map([1, 2, 3], "return arg * arg")  // once for each item, spread over all threads
```

Helpers may compute, use `malloc` and `printf`. Everything else goes through `on_main()` in C; Wren tasks do that by
themselves. A crash or Ctrl+C on a helper ends the program, not the system. A program that is not written for it still
runs on one thread. The browser, the compiler and drawing do too, for now. If a start ever stops while waking the
threads, the next one uses only the main core (`cores all` tries again). Tests: `tests/vm/cores.py`, `tests/vm/lag.py`.

## Sleep and the laptop lid

Closing the lid (or typing `sleep`) saves the session and switches the PC off. The next start skips the boot menu
and puts back the tab, folder, terminal text and history, unsaved editor text, the web page and the files folder
("Welcome back"). A program can keep its own state with `Session.onSleep { ... }` and `Session.get/set`.
This is not hardware standby: the PC's firmware drivers that sildenOS runs on cannot survive real standby, and on the
Yoga 6 13ABR8 that standby is unreliable anyway. It uses no battery while closed.

- To have opening the lid start the laptop: firmware setup (F2 at power-on), Configuration, **Flip To Start** on.
- `lid` shows the switch, `lid nothing` makes closing do nothing, `lid sleep` turns it back on, `lid off` stops reading it.
- The lid is read through ACPI (the LAI interpreter). If a start crashes while reading it, the next start skips it.

## Battery

The battery level is at the top right (`BAT 87% ↓` on battery, `↑` while charging) and in LIVE_STATS with the time
left or until full. `battery` shows the details: capacity now and when new (how worn the battery is), power flow,
voltage and charge cycles. Below 10 % on battery the top bar warns; `sleep` then saves everything and switches off.
The battery is read through ACPI every 20 seconds, with the same time limit as all firmware code. Programs get it
with `Sys.battery` (Wren) or `battery()` (C).

## Temperature, speed and fan

The processor temperature is at the top right and in LIVE_STATS, with the fan speed if the laptop tells it. `temp`, `power` and `fan` show more. The
sensor inside Ryzen processors is read directly, otherwise the ACPI thermal zones; the fan speed comes from the laptop's embedded controller.

**Speed.** Without an operating system that says otherwise, every core may run at its highest speed, which costs several times the power for a little more
work. sildenOS sets one limit for all cores, twice a second (`src/kernel/power.c`): it goes down when the processor gets warmer than its mode wants,
and up again when it is cooler. Below it the processor chooses by itself. Linux and Firefox run under the same limit.

| Command | |
|---|---|
| `power` | mode, temperature, watts, speed and the limit at the moment |
| `power auto` | the usual one: quick, up to half of the boost, and about 68 °C at most (4 less on battery, 12 more while Firefox plays something). While Firefox plays or keeps drawing there is also a lowest speed, one and a half times the normal one (one and a quarter on battery), unless the PC is hot. The main core, which runs sildenOS itself, keeps its normal speed up to 92 °C |
| `power quiet` | cool and silent: below the nominal speed, about 58 °C, Lenovo's quiet profile, half as many pictures from Firefox |
| `power full` | everything, up to about 85 °C |

This works on Ryzens with CPPC (Zen 3 and later) and, more coarsely, with P-states. The limits of the firmware and of the processor itself stay in force
underneath. If the PC stops while this is tried for the first time, the next start leaves it alone; `power auto` tries again.

**Fan.** The laptop's controller runs the fan by itself, whatever the operating system does. sildenOS helps (`fan auto`, the default): from 65 °C, or from
56 °C with the fan standing still, it switches Lenovo's fan mode to "efficient thermal dissipation", and back below 52 °C. `fan max` keeps that on and
chooses Lenovo's performance profile, which cools the most; `fan firmware` leaves everything to the laptop. **`fan test`** works all threads for 90 seconds
and shows temperature and watts. From 90 °C the top bar warns; if 100 °C lasts, sildenOS saves and switches off. A program that never calls the system is
stopped after 20 seconds at 95 °C (Ryzen only).

**Desktop PCs** (by what the firmware says about the case) get other limits, for their larger coolers: about 75, 65 and 88 °C for `power auto`, `quiet` and `full`. On Gigabyte boards sildenOS reads the chip that watches fans and temperatures
(ITE IT8689E, IT8628E, IT8620E; `src/kernel/board.c`). It runs the fans by the curves of the firmware setup. From 82 °C, or with `fan max`, all are asked for full speed, and below 66 °C they get back what was set before; some boards of this maker
are known not to obey, and then `fan max` changes nothing. An NVIDIA card is asked for its temperature, if it tells; it runs its own fans. Test: `tests/host/board_test.c`.

**ThinkPads** have a fan register in their controller instead (0x2F, as Linux thinkpad_acpi uses it): "by itself" normally, "full speed" for extra cooling.
It is only touched when the laptop's own ACPI tables name exactly that register `HFSP`. A restart gives it back.

`hardware` shows on one page what the PC is made of, for a photo; there are no serial numbers or addresses in it.

Tests: `tests/vm/power.py` (a laptop made of numbers, then a pretend Ryzen), `tests/vm/fan.py`.

## Internet

`net` shows the connection and the hardware. sildenOS connects by itself through:

- **a phone with USB tethering** (Android: Settings > Hotspot & tethering > USB tethering), also when the phone is on Wi-Fi
- **a USB network adapter** that supports the CDC-ECM or CDC-NCM standard, directly or as its second mode
- **a built-in network port** that the PC's firmware has a driver for
- **Wi-Fi** with a MediaTek MT7921 card (PCI 14c3:7961, also sold as AMD RZ608; in the Lenovo Yoga 6 13ABR8) or an MT7902 (14c3:7902; on the Gigabyte B650E EAGLE WIFI6E: works after a cold start; after a `reboot` it often did not answer, so since 2.02 its slot is reset before a restart and at every start, which is not yet tried there; if it does not answer, `poweroff` and 30 seconds without power help)

A cable comes before Wi-Fi. When it gives no address within 6 seconds, or is pulled, Wi-Fi takes over; `net` then says what was left out. Tests: `tests/vm/twonets.py`, and `tests/vm/netpull.py` for a dock that is unplugged. Realtek's ports on the mainboard (RTL8111/8168, RTL8125) have a driver of their own, `src/kernel/rtl.c`, so the firmware's network stack need not be on; the log says which card there is. Tests with a pretended card and a pretended server: `tests/host/rtl_test.sh`, `tests/host/net_test.sh`.

**The cable as a network of its own.** Without a router nobody hands out addresses, so a cable to a switch with a few other computers brings none, and Wi-Fi takes over. `cable 10.0.0.1/24` gives this PC an address there, and then both are in use: what begins like that address goes over the cable, everything else over Wi-Fi.
The others need addresses that begin in the same way, each another one. `cable` shows who has been heard, `cable off` makes it an ordinary connection again; it is kept in `/system/cable.cfg`. The firewall lets ssh (TCP 22) out to that network and ping both ways, and nobody there can connect to this PC, or speak for
somebody on the other network. Should both have the same numbers, the one with the internet comes first, unless the cable's is the smaller one. Test: `tests/host/lan_test.sh`.

iPhone tethering does not work. Commands: `web`, `get`, `ping`, `dns`, `net`, `firewall`, `cookies`.

### Firewall

Always on, and everything is closed except this short list (`src/kernel/firewall.c`):

| Direction | Open | For |
|---|---|---|
| out | TCP 80, 443 | web pages and `get` |
| out | UDP 53, only to the network's own name server | looking up names |
| out | UDP 67, answers only within 12 seconds of asking | getting an address (DHCP) |
| out | TCP 22, only to the network on the cable, when it has one of its own (`cable`) | ssh |
| both | ICMP (at most 20 pings a second are answered; redirects are ignored) | `ping` |
| in | answers on connections we opened | |
| in | TCP 4747 from your own network, only while `testlink` is on | another PC that tests this one |
| out | UDP from port 1024 on to servers in the internet, only for Discord; answers only from who was written to in the last minute | calls in Discord |
| out | TCP 2053, 2083, 2087, 2096 and 8443 to servers in the internet, only for Discord; answers only from who it has connected to | the server of a call, encrypted |
| out | Wren programs only (`Net`): devices on your own network, any port; name and time servers | NETWORK_TOOL |

Nobody can open a connection to sildenOS, except while `testlink` is on: attempts get no answer at all. IPv6 is not supported and is ignored. Packets
with a false sender, odd TCP flags or an unasked address are dropped, and nobody else can pose as the router just by
saying so (ARP answers count only when we asked). A program's `Net.get` reaches a closed port only on your own network, at an
address written in numbers, and only for that one connection. Web pages can never do this.

`firewall` shows the list and what was blocked lately. `firewall allow tcp 8080` opens a port (also `8000-8100`, `udp`,
and an address after it), `firewall block tcp 8080` closes it, `firewall allow | block icmp` is ping, `firewall reset`
brings the standard list back. The list is kept in `/system/firewall.cfg` through restarts, upgrades and rollbacks.
`firewall off` lasts until the next start; the status panel then shows OFF in red. Programs: `Sys.firewall` (Wren),
`fw_status()` (C). It guards against the network, not against programs you run yourself: those have the whole machine.
Tests: `tests/host/firewall_test.sh` (the rules) and `tests/vm/firewall.py` (scans and tricks from a neighbour machine).

### The test link

For a PC that is only there to try sildenOS on. Another computer on the same network can use it from afar: type, point, take pictures of the
screen, read the log, copy files, install a build and restart. Off until you ask for it.

| Command | |
|---|---|
| `testlink on` | switches it on and shows the address and a code of 20 characters. It stays on after a restart |
| `testlink on login` | the same, and the link may also open the PC when it is locked, for tests that restart it |
| `testlink` | is it on? The address and the code |
| `testlink new` | another code; the old one is worth nothing any more |
| `testlink off` | ends it and forgets the code |

TEST LINK stands in the top bar all the time, brighter while somebody uses it, and a message says who connects.

**Whoever has the code can do everything on this PC**, so keep it off where you have anything private, and off when you do not need it. What guards it:
only addresses of your own network are heard; without the right code nothing is answered; the code itself never crosses the network; every connection has
new keys (X25519, then ChaCha20-Poly1305); on the disk the code is sealed with the PC's own key. While the PC is locked, the link can only type, point
and see the screen, like anybody in front of it.

On the other computer (sildenOS with `tools install`, Linux, or Ubuntu inside Windows; the last two need `python3-cryptography`). On sildenOS put `python3` before it:

```
tools/testlink.py pair 192.168.1.20 ABCDE-FGHJK-LMNPQ-RSTUV
tools/testlink.py run "browser report"
tools/testlink.py shot screen.png
tools/release.py --pack my.pack && tools/testlink.py update my.pack
```

`tools/testlink.py` alone lists the rest. The same by hand: `update file my.pack` installs such a build. How it works: `src/kernel/testlink.c`; the test is `tests/vm/testlink.py`.

**HTTPS** uses TLS 1.3 (`src/kernel/tls13.c`, built from BearSSL's parts) and falls back to TLS 1.2 by itself for
sites that only speak that. Certificates are checked against the Mozilla roots (`src/certs/roots.der`, refresh with
`tools/mkroots.py`); a site with a bad certificate is refused, never retried in a weaker way.

## sildenWEB, the small built-in browser (`browser silden`)

sildenWEB shows pages the way other browsers do: style sheets, columns, tables, pictures, the page's own letters and
icons, forms, and their JavaScript.

| Key | |
|---|---|
| `G` or Ctrl+L, or a click on the address | type an address or search words (DuckDuckGo) |
| Backspace or Alt+Left, Alt+Right | back, forward |
| arrows, PgUp, PgDn, Space, Home, End, fingers, wheel | scroll |
| Tab, Shift+Tab, Enter | next link or field, the one before, press it |
| `/` or Ctrl+F | find on the page; Enter next, Shift+Enter the one before |
| `R`, Esc | load again, stop (also a script that keeps working) |
| `B`, `H` | bookmark the page (`/home/bookmarks.txt`), start page |
| `S` | save the page in `/home/downloads`; other kinds of files are saved there when you open them |
| `J` | JavaScript off or on, for all pages |
| `V` | read the page through a reader service, see below |
| `I` | how many files, how long it took |

Drag over text (or rest a finger on it and drag) to highlight it, Ctrl+C copies. The page follows the text size of the
system: pinch, or Ctrl with + and -. Letters and colours of forms are the page's own; when a page has a dark version,
that one is shown.

**What it can do**: HTML in any state of repair, CSS with flex, grid, floats, tables, positioning, variables, `calc()`,
media queries, nesting, gradients, shadows and rounded corners; PNG, JPEG, GIF (the first picture), WebP and SVG; TrueType,
WOFF and WOFF2 fonts; gzip, deflate and Brotli; UTF-8 and the western alphabets. **Not yet**: video and
sound, animations, pages inside pages (`iframe`), drawing by scripts (`canvas`), `position: sticky` and `fixed` while scrolling (they stay in their place on the page), file uploads,
AVIF pictures, letters that are not in the fonts here (Chinese, Arabic ...).

**JavaScript** is run by [QuickJS-ng](https://github.com/quickjs-ng/quickjs), which knows the language up to ES2023 and more.
What browsers offer to scripts on top of the language is in `src/web/dom/*.js`: elements and events, forms, timers, `fetch`,
modules, history, storage, custom elements, observers. It is read when a page opens, so you can change it and see the effect
on the next page. React, Vue, Angular, Svelte, Preact, lit, jQuery, htmx and Bootstrap were tried and work. Missing, besides
the above: `Worker`, `WebSocket`, `IndexedDB`, WebAssembly. The engine is an interpreter, so pages with a lot of script take
longer than in Firefox or Chrome. `js log` in the terminal shows what the scripts of the page wrote and what went wrong, and
`js document.title` runs something in it.

What a script may do: only things in its page. It gets to read another site's answers only when that site allows it, reaches
nothing in your network at home unless the page itself comes from there, cannot see cookies that a site keeps from scripts,
and cannot save files or open files of this PC. `localStorage` is kept per site in `/system/storage`; `cookies clear [site]`
removes that too. While a script works, the pointer, scrolling and everything else go on; after 30 seconds it is stopped,
with Esc sooner. A page can use up to 600 MB. The engine is not kept apart from the rest of the system by the processor, as
it is in other browsers: for banking and the like, take one of those.

**Loading**: up to 16 files at a time, 6 from one site, over connections that are kept open; pictures far below are
fetched when you get near them, and unpacked on the other processor cores. Style sheets, fonts and pictures are kept in
memory for a while, so the next page of the same site is quick.

**Private**: `cookies` lists the cookies per site and `cookies clear [site]` removes them. Those with an end date are kept in
`/system/cookies.txt`, the rest until the PC is switched off. Parts of a page that come from *other* sites get no
cookies and may not set any, and they only hear which site you are on, not which page. A page that is encrypted never
loads parts that are not.

**V** reads a page through **Jina Reader** (`r.jina.ai`): a free service, without a key up to 20 pages a minute, that opens
the page in a real browser and sends back the result, for pages that do not work here. Links followed from there stay in
reader mode (`reader` in the address bar) until V is pressed again. The service sees the addresses you read through it, but
not your cookies. Sites that need you to log in cannot be read this way.

How it is made: `src/web/` is the page engine, which knows nothing about the rest of the system (`dom.c` HTML, `css.c`,
`js.c` and `dom/` JavaScript, `layout.c`, `paint.c`, `font.c`, `woff.c`, `brotli.c`, `image.c`). `src/kernel/page.c` loads pages and handles clicks and keys, `pagejs.c` runs their scripts,
`http.c` and `fiber.c` fetch many things at once, and `src/live/web.wren` is everything around the page (class `Page`),
so that part can be changed while it runs. `tests/host/web.sh` builds the engine for Arch: `build/web_host page.html out.png 1200 900`
draws a page into a picture, to compare with another browser.

## User, password and lock

- The first start of an installed sildenOS asks for a user name and a password (Esc: not now). After that the password is asked for at every
  start, also after sleep and in safe mode. Linux and Firefox get ready behind the form meanwhile.
- `lock` or Start+L locks at once, and it locks by itself after 10 minutes without use: `lock after 5`, `lock after off`. What runs goes on.
- `user password` changes the password, `user name` the name, `user remove` starts the PC without one again, `user new` makes one later.
- After three wrong passwords the next try has to wait, longer every time.
- **Forgotten**: start from the USB stick and choose *Forgotten password*. It removes the password, not your files, and the next start asks for a new one.
- **What it protects against**: somebody who sits down at your PC. The disk is **not encrypted**: with a USB stick, or the disk in another PC, the
  files can be read. A password for the firmware's setup and boot menu (F2) makes that harder. Snapshots from before 1.14 do not know of the
  password and start without it; `snap delete <name>` removes them.
- **With a finger**: `fingerprint add Thumb` (or SETTINGS, User and lock) asks for the password and then for the finger, 12 times, each time a little differently. From then on
  it opens the lock screen. After a start the password comes first, and after five unknown fingers only the password works. `fingerprint` lists the fingers, `fingerprint test`
  shows the mark of every touch (680 opens the lock), `fingerprint remove 1 | all` forgets them, `fingerprint report` says whether the reader answers. Known so far: EgisTec EH576 (USB 1c7a:0576), as in the Yoga 6.
  - **How sure it is**: less than a password. The reader sees 5 x 4 mm of skin and leaves the comparing to sildenOS. On a Yoga 6 the right finger was known at the first touch 7 times of 10, and 13 touches of wrong
    fingers stayed far below. With fingers made by a computer no stranger of 2400 came in, but 5 of 2400 touches of a finger whose ridges run exactly the same way did. Whoever needs more leaves it off.
  - `/system/fingers` is sealed with the key in the firmware's memory; neither `cat` nor programs in Wren get to see it. `user remove` deletes it.
  - Made of: `src/kernel/fingerprint.c` (the reader, the fingers, the lock), `fpmatch.c` (is it the same skin?), `xhci.c`. Tests: `tests/vm/fingerprint.py`, with a reader written in Python, and `tests/host/fpmatch_test.py`.
- `/system/user.cfg` has the name and a hash (PBKDF2, HMAC-SHA256, as many rounds as take a quarter of a second), never the password.

## When something goes wrong at the start

- `lag` shows how busy the PC was in the first two minutes after the start, and with what (`tests/vm/bootlag.py` measures the same). It ends with how far apart the clocks of the processor's cores were; `cores` and `browser report` say so too.
- `log` shows what has happened since the start, with seconds, also what Linux said; `log last` the start before this one. It is saved every two
  seconds while the PC starts, every second while the NVIDIA card is in use and every fifteen otherwise, so after a freeze it tells how far it came. When a start did not end with a proper restart or switching off, the next one says so, and `log crash` shows its last lines (test: `tests/vm/crash.py`). `log last LINUX` shows only lines with that word.
- With `browser boot on`: when the PC stops while Firefox starts with it, the next start leaves Firefox out. F5 opens it; `browser boot off` leaves it out always.
- `browser report` shows what Firefox and its Linux are doing at the moment, for when the WEB tab hangs, how long its start took and with what, how evenly the pictures came when you last looked at it, what kept sildenOS waiting in the last minute, gaps in the sound, and heat and speed; it is also written to the log 40 seconds
  after Firefox has appeared.
- Any key at the splash screen goes to the desktop without waiting. `S` at the very first screen is safe mode.
- `mouse` says where the last click went, and how much of the pointer's messages Linux has taken.

## The lights in the case

`lights window`, or LIGHTS in the search: colours and effects for what hangs on the headers of a Gigabyte board whose lights are driven by ITE's chip on USB (048d:5711, 5702 or 8297, "RGB Fusion 2"): three for strips and fans whose LEDs have a colour each, one for strips of one colour. The chip does the effects by itself. Brightness and speed are sliders: with the mouse, or the wheel above them. `led theme` gives
them the colours of sildenOS' theme, another one on each header, also when that changes (F12). They are made stronger, since pale ones look white as light. In the terminal, in few words and any order: `led white`, `led static blue`, `led pulse pink`, `led static vaporwave` (a theme: another of its colours on each header), `led 1 red`, `led brightness 40`, `led speed 8`, `led off`, `led on`, `led rainbow`, `led fade` (the colours run into each other along each strip; `led fade vaporwave`, `led fade red blue`, `led theme fade`), `led theme`, `led scan`, `led measure 1`; `led help` lists them, and Tab completes. `lights` is the long way to the same.

**How many LEDs there are** nobody has to guess. `lights scan` (A in the window) lets the chip ask each header; strips and fans of the newer kind ("ARGB Gen2") answer one by one with their number. The older kind cannot answer, since its wire leads only one way, whatever program one uses. For those, M in the window walks a white LED along: when it stands
on the last one, Enter; everything else is dark meanwhile. A wave always goes over all headers together, as the chip has it. That is kept in `/system/lights.cfg`, and set again at each start. Nothing is sent to the chip before you have used it, and nothing is ever written into its own memory. A keyboard, so far Glorious' GMMK Pro, has the main colour too, when its firmware is QMK with VIA switched on; with a brightness of its own (`led keyboard 60`); any other firmware is left alone, and nothing is saved in the keyboard (`src/kernel/kblight.c`, `tests/host/kblight_test.sh`). While the PC is locked all of these lights are off. Lights of memory and graphics cards are not reached yet. `src/kernel/rgb.c`, `src/live/lights.wren`; test: `tests/host/rgb_test.sh`.

### A new firmware for the keyboard

`kbflash file.bin` is for Glorious' GMMK Pro of the first version, whose chip is an STM32F303. It waits three minutes for the keyboard to come in its loader: pull the cable, hold Esc, put it in again (or Fn+Backspace with QMK's own keys). Then it saves all of the old firmware, with keys and settings, as `/home/documents/keyboard-<time>.bin`, writes the new one, reads it
back and compares. Another chip, or a file that is not for this keyboard, is refused; what cannot be saved first is not written. `kbflash save` only saves, and the saved file can be given to `kbflash` to go back. The loader itself cannot be overwritten. `src/kernel/kbflash.c`, test: `tests/host/kbflash_test.sh`.

## Programs (F6) and NETWORK_TOOL

Every folder in `/home/programs` with a `main.wren` is a program, or with a `main.py`, `main.js`, `main.lua` or `main.c`: these run in the terminal until they end ("Programs in your language"). The PROGRAMS tab lists them; its name in the terminal starts one as well.

PROGRAMS also lists Firefox, Steam, Discord, the games that Steam knows, and programs for Linux (AppImages and others) in `/home/apps`, `/home/downloads` and `/home/.local/bin`. `programs scan` (S) looks for them, `programs start <name>` (Enter) starts one, a game through Steam.
`programs boot <name> on` (B) starts it with the PC: programs of your own, Firefox, Steam and Discord, also in SETTINGS, Startup programs (`steam boot on`, `discord boot on`, `browser boot on`). Steam and Discord wait until you have signed in and the network is there, and come without their windows. `programs uninstall <name>` (U) asks first. Programs of your own and files for Linux go to the trash; Firefox, Steam and Discord go for good, with their settings and sign-ins, Steam also with its games on this disk. A game on this disk is uninstalled by Steam, which asks once more;
one on another drive stays, as sildenOS only reads that drive. Programs for Windows outside of Steam are not listed: sildenOS cannot run them. `src/kernel/apps.c`; tests: `tests/host/apps_test.sh`, `tests/host/programs_test.py`.

- `programs new Weather` makes a small one that works. Change it in the editor and save: it starts again at once, and an error shows its line.
- `import "Modules/Core/text" for Text` in a program means the file in its own folder. `Tabs.add("NAME", object)` gives it a tab,
  `Timer.every(1000) { ... }` goes on in the background, `Programs.folder` is where it can keep things.
- `Net` asks the network without waiting: `Net.ping(ip, ms)`, `Net.arp`, `Net.tcp(ip, port, ms)`, `Net.udp(ip, port, bytes, ms)`, `Net.get(url)`; look
  at `done` in a timer. The firewall lets such questions go to your own network and to name and time servers, nowhere else.
- `pkill <name>` (also `kill`, or `programs stop <name>`) ends a program, `programs boot <name> on` starts it with the PC.
  `plist` lists what is running with ID, processor use, memory and time; `pkill 12` takes an ID as well. Parts of sildenOS itself cannot be ended.
- `Tabs.add("NAME", object, 48)` gives the tab the part at the right, 48 columns, instead of LIVE_STATS: draw in `Screen.panel`. `Screen.scrollBegin`
  and `Screen.scrollTo(line)` make a list scroll by pixels. `Sys.processes` and `Sys.threads` are what SILDSCOPE shows. Firefox can read `/home/programs` but not change it.
- `/home/programs/built-in` has the small ones: a single file for each, `.wren`, `.c`, `.py`, `.js` or `.lua`, whose name is a command (`matrix`, `clock`, `plasma`, `hi`, `snake`, `life`, `stars`).
  Put a file there and it is one too, at once when you save it in the editor, otherwise from the next start. A file is read when its command is first used.
- What NETWORK_TOOL finds out is kept on this PC only, in its `Data` folder, and nothing of it is in the source or sent anywhere. It is encrypted (ChaCha20 and Poly1305, `src/kernel/vault.c`)
  with a key that is in the firmware's memory and not on the disk, so the disk or a copy of it is worth nothing elsewhere; the folders' names tell nothing either. `cat` opens these files on this PC.
  It is no password: whoever uses the PC while it is open sees what you see. If the firmware's memory is erased, the tool begins anew. The list (E) and the report are readable files in
  `/home/documents`, made only when you ask for them. Programs of your own have the same with `File.writeSealed` and `File.readSealed`.
- An upgrade replaces the files of the programs that come with sildenOS and keeps their `Data`; your versions go to `/home/before-upgrade/programs`.

**Pictures in a terminal.** Programs for Linux can draw with the kitty graphics protocol, by "Unicode placeholders": PNG (also JPEG), RGB and RGBA, as data or as a file. 64 pictures, 32 MB each and 128 MB together; the oldest ones go first. `src/kernel/termpic.c`, test: `tests/host/termpic_test.sh`.

**The add-on for Claude Code** is in `src/claude/silden-chat`, and `claude` copies it to `/home/.claude/skills/silden-chat` once for each version. What was there before is kept in `/home/before-upgrade`.

**SILDSCOPE** (`sildscope`) shows live what `plist` prints: a bar each for the processor, memory, disk and an NVIDIA card, the processor over the last minutes, a bar for each thread, and a list that `C M T N I` sort by processor use, memory, time,
name or ID. `K` stops the chosen program, Enter opens it. 100% is one thread. A thread that Linux has, but sleeps on, does not count. sildenOS has no processes like Linux: programs and live files take turns on
the main core, "background" is work given to another thread, and Firefox is one line with all the threads of its Linux. "sildenOS (Linux)" is what the threads that run Linux programs need beside those programs. The graphs in the list share one scale; its top stands above them. Test: `tests/host/sildscope.sh`.

**Who comes first.** When Firefox, Discord, Steam and programs in terminals want more than the processor has, the window that has the keys is served before the others; those still get a part, so nothing stands still. So it matters which window you work in: Steam updates itself more slowly while you type in Firefox. Tests: `tests/vm/lxfirst.py`, and `tests/vm/lxmany.py` for a program that writes thousands of files.

**NETWORK_TOOL** is the PowerShell tool of the same name, written anew in Wren: a map of the network, every device with maker, name, services and
open ports, answer times, the path to a server, Wi-Fi signal and channels, a speed test, outages minute by minute, security checks with a grade
(false router, open Telnet, name servers that lie, ports the router has opened ...), and tools (port scan, router, SNMP, health check, who owns an address,
a report ...). Keys 1 to 0 and T choose the page, H lists all keys, S opens the settings.
Nothing is asked before `R` is pressed, except which router this is. One press is one scan, and from then on the connection is watched; `V` scans again and again
(`scan=60` in the settings: seconds between). The chosen device is told about at the right on every page. In TOPOLOGY the arrow keys go from device to device.
Once a day it asks each device what it is (greetings to 28 ports, UPnP, SNMP with the password "public", the title of its web page); `look=off` in the settings stops that.
What you type yourself (name, room, kind, note) always counts more than what it finds out. It logs in nowhere.
Its folder is laid out like the original: `Modules/App`, `Core`, `Network`, `Security`, `Tools`, `Tabs`. What it sends where is in its `README.txt`.
Tests: `tests/host/network_tool.sh` (every page and tool without the emulator, in seconds), `tests/vm/login.py`, `tests/vm/programs.py` (also Tab, `plist` and SILDSCOPE; a pretended home network, `tests/vm/lan.py`), `tests/vm/topology.py` (scrolling with 60 devices), `tests/vm/builtin.py` (the small ones).

## Firefox (F5)

The WEB tab is Firefox, the genuine one from Mozilla, in the version for Linux. It runs as a program of sildenOS (see "Programs made for Linux"): directly on the processor, with
no Linux underneath and no virtual machine. sildenOS answers what it asks an operating system for, and is the window server that it draws its window on (Wayland).

- **Installing**: press the button in the tab. The newest Firefox comes from Mozilla (about 80 MB), its checksum is compared, and it opens. From then on it keeps itself up to date.
- **Coming from 1.81 or older**, where Firefox lived in a virtual machine: open it as always. The first time it is moved, with bookmarks, passwords, sign-ins and settings, which takes a
  minute and no internet. The old copy stays where it was, in `/system/linux/data.img`, until you say `browser tidy`.
- **It starts when you open it**, not with the PC, so that the PC is there quickly. `browser boot on` starts it with the PC instead: the splash screen then
  stays until Firefox shows itself, at most half a minute; any key ends that. `log` has a line `start:` that says how long it took.
- **Start+Q puts it away**: Firefox works on unseen for 40 seconds, longer while something large is being downloaded, and then draws nothing more. Start+B, F5 or `web` brings it back
  as it was. When less than a twelfth of the PC's memory is free, it is closed for good. `browser close` does that at once. Ctrl+Q does nothing in Firefox.
- F1 to F12 and the Start key stay with sildenOS, so you can always leave the tab; every other key, the pointer, clicks and two
  fingers (to scroll and to zoom) go to Firefox. It goes on while you are in another tab. `web <address or words>` opens a page from the terminal.
- **Files**: downloads go to `/home/downloads`. Firefox sees `/home` as it is; `browser share downloads` gives it only `/home/downloads`, `browser share off` nothing, `browser share home`
  all of it again, from its next start. `/home/programs` can only be read. On a disk where `/home` is still on FAT32, no file can be larger than 4 GB.
- **Copy and paste**: there is one clipboard, for text and for pictures. Text that you copy in Firefox can be pasted in the terminal, the editor and the other tabs,
  and the other way round. A screenshot can be pasted into a page, and a picture copied in Firefox is saved with V in FILES (as PNG).
- **What stays**: Firefox and its profile, in `/home/.firefox`. Deleting that folder while Firefox is closed starts afresh.
- **Safety**: it has page tables of its own in which nothing else exists, and runs at the processor's lowest level. Of the PC's files it can reach `/home` as above, never `/src` or
  `/system`, except for the programs and libraries that come with it, which nobody can change. The firewall counts for it as well. Firefox' own division into processes stays; its
  additional sandbox, which needs a real Linux, is not there.
- `browser silden` gives the tab to sildenWEB, the small built-in browser; `browser firefox` changes back.
- No graphics acceleration, no camera.
- How it is made: `src/kernel/fox.c` (starting, installing, moving it), `wl.c` (its windows), `lxsock.c` (sockets), `linux.c` (the tab).
- **The virtual machine is still there**: `browser how vm` runs Firefox in it, in a Linux of its own, as before 1.82, and `browser how direct` goes back. That one needs an AMD processor
  with virtualization switched on in the firmware ("AMD V(TM) Technology" or "SVM Mode"). It keeps its Firefox in `/system/linux/data.img`, and `/home` is `file:///home/silden/sildenOS/`
  there. `/system/linux/linux.cfg` may hold `mb=4000`, `cores=6` and `append=scale=2` (larger pages). `src/kernel/vm.c` (processors, memory), `vmdev.c` (disks, network, screen, keys),
  `share.c` (shared folder, clipboard), and `linux/`: the kernel, `base.sh` for the image with the programs, `system/` with the start program and the installer. See `linux/README`.
- `linux test` measures how well that Linux runs on this PC, `linux status` says what it uses. Tests: `tests/vm/foxdirect.py` (Firefox), `tests/vm/ffvideo.py` (a video with sound, fingers),
  `tests/vm/foxmove.py` (moving), `tests/vm/foxhang.py` (other programs beside it), `tests/vm/foxspeed.py` (how long pictures and a video take, and where the time goes), `tests/vm/lxqueue.py` (its files on the way to the disk), `tests/vm/foxstart.py` (how long Firefox takes to start, step by step), `tests/vm/filmbare.py` (how evenly pictures arrive from a program that hardly computes), `tests/host/wl_fuzz.c` (nonsense for its windows), and for the virtual machine `tests/vm/linux.py`, `tests/vm/firefox.py`, and after that one `tests/vm/share.py` (files, clipboard), `tests/vm/sharepic.py` (pictures on the clipboard) and `tests/vm/files.py` (the shared folder compared with a normal one).

## Discord
The DISCORD tab is Discord's own program for Linux, the one from discord.com, not their web page. It runs directly on sildenOS as Firefox does: no Linux underneath, no virtual machine, any 64-bit processor.
It is not a part of sildenOS: the PC fetches it from Discord when you ask for it, and Discord's terms of service apply to it.

| | |
|---|---|
| `discord` | opens Discord in its tab, or comes back to it. The first time the tab has a button that installs it: about 170 MB come from Discord, and need 500 MB on the disk |
| `discord close` | ends it. Firefox goes on, and the other way round |
| `discord report` | how it runs |
| `discord remove` | deletes it from this PC, with its sign-in |

- **Signing in**: with e-mail and password, or with the QR code and Discord on your phone. When nobody is signed in, Discord asks the browser at its start whether you are signed in there, so a page may open in Firefox. That is
  Discord's way on every system.
- **Keys, pointer and clipboard** work as in Firefox: F1 to F12 and the Start key stay with sildenOS, everything else goes to Discord, and there is one clipboard for all.
- **Its own cross only hides it**, so that messages and calls still arrive: the tab goes out of sight, `discord` brings it back, `discord close` ends it. A new message is told in the corner while you do not see Discord.
- **Links** open in Firefox, if that is installed, and only while you see Discord's tab.
- **Files**: Discord sees `/home/downloads` and its own folder `/home/.discord`, nothing else of `/home`. To send a file, put it into `/home/downloads` first.
- **Sound** goes through the same mixer as Firefox' sound, so both can be heard at once. Each microphone is there under its own name; choose one in Discord and sildenOS listens to that one while Discord does. The standard entry is the one chosen in sildenOS (`sound input`), and says which that is. Where the sound comes out is chosen in sildenOS (`sound output`, or quick settings): it plays in one place at a time.
- **Calls** need datagrams (UDP). The firewall lets those of Discord out to servers in the internet, from port 1024 on, never to your own network, and lets in only answers from a server that Discord wrote to in the last
  minute. `firewall` shows how many there are at the moment.
- **Showing a screen** in a call: when Discord asks, a window of sildenOS asks you which screen it may be; closing it means none. Until you have chosen, Discord has no way to a picture, and it only ever gets that one screen. SHARING stands in the top bar
  meanwhile; a click there, or `share stop`, ends it. Everything on that screen is seen, also messages that come in. A screen wider than 2560 pixels is sent at half its size. Single windows and the sound of programs cannot be shared yet. Linux has a portal and PipeWire for this; here two small
  programs speak for them (`linux/share`, finished in `src/share`), and `src/kernel/cast.c` copies what is drawn. While a screen is shared, `log` says every ten seconds how long the datagrams of the call have waited for the main core. Tests: `linux/share/test.sh`, `tests/host/cast_test.sh`, `tests/host/burst_test.sh`.
- **Updates**: Discord fetches them by itself when it starts.
- **Safety, please read this**: Discord is built on Chromium, which normally locks up the part that shows messages, pictures and pages in a "sandbox" of its own. That sandbox is made of parts of Linux that sildenOS does not have, so
  **it is switched off**. If somebody finds a hole in Discord and sends you something that uses it, there is no second wall inside Discord: they could do all that Discord can, which is to use your Discord sign-in, read and change
  `/home/downloads` and `/home/.discord`, listen to the microphone and use the internet. The wall around Discord is still there: it runs at the processor's lowest level with page tables of its own, and reaches no other files of yours,
  not Firefox' passwords, not `/system`, no devices and no computers in your own network by datagrams. It does not see the other programs either, and cannot stop them; only `/tmp` is common to all of them. Whoever does not want that uses Discord in Firefox, which has the same gap, or on another PC.
- **Not tried yet**: signing in, calls, whether its sound is heard, and the microphone. Tests go as far as the page for signing in.
- **Not there**: video from a camera, sharing the screen, notifications outside its window, the overlay for games, acceleration by the graphics card.
- How it is made: `src/kernel/fox.c` (installing and starting, together with Firefox and the sound), `linux.c` (the tab), `lx.c`, `lxfs.c`, `lxsock.c`, `lxwatch.c` (what it asks an operating system for), `wl.c` and `keymap.c`
  (its window and keys). `linux.cfg` in `/system/linux` may hold `discord=` and more words for its command line, for tests. Tests: `tests/vm/discord.py` (needs the internet, signs in nowhere), `tests/vm/discfox.py` (beside Firefox), and on a PC with Linux
  `tests/host/lx_host.sh` (the same layer as a program there) with `tests/host/lx_calls.c`, which has to say the same on Linux and on sildenOS.

## Steam

Steam runs as Firefox and Discord do: Valve's own client, directly on sildenOS, in the STEAM tab. It needs no virtualization, so it also runs on Intel processors.

| | |
|---|---|
| `steam` | opens Steam, or comes back to it. The first time it fetches the client's two first parts from Valve (7 MB, checksums compared), and these fetch the rest, about 500 MB. Before that it fetches the graphics that Steam needs (`/system/linux/games.img`, 77 MB, made by `linux/games.sh`) from the release; `update` keeps them up to date |
| `steam install` | only fetches these graphics, or newer ones |
| `steam close` | ends Steam. Start+Q only puts it out of sight, and downloads go on. In a game Start+Q asks it to end; once more, from 1.5 to 30 seconds later, ends it at once, with what was not saved |
| `steam report` | how it runs |
| `steam remove` | deletes it, its games and its sign-in (`/home/.games/steam`) |
| `steam install nvidia` | NVIDIA's own files for the graphics card, see below |

The first start takes a few minutes, and Steam's window closes and opens again on the way. Its friends list, the news and everything else that it opens are windows of their own, see [Windows](#windows-of-programs).

**This is new.** What was tried is the client up to its window for signing in, and small Windows programs with Wine (32 and 64 bits, Direct3D 11 and 12), not a game out of Steam's library. Everything is drawn by the processor so far: light games may work, large ones are too slow.
Programs of Linux with 32 bits do not run, and neither do games whose copy protection or cheat protection needs more of Linux than there is; nothing is done to get around these.

**Games and the screen:** a game gets the whole screen as soon as it opens its window, without a frame and without the bar. **Start+F** makes it a window among the others, and the same keys give it the screen back. It goes on drawing as large as before meanwhile, and its picture is made smaller. On the whole screen **Start+Shift+F** changes its shape: as wide as the screen, 21:9 or 16:9, with black beside it. **Start+Shift+R** lets it draw half as many pixels each way, four times less work, and back. sildenOS makes the picture as large as fits and never changes its shape. Both are remembered in `/system/games.cfg`. F1 to F12 belong to the game while it has the screen.

**The graphics card for games (an experiment):** where NVIDIA's driver runs in sildenOS, games in Steam may use the card when the folder `/home/.games/card` is there as Steam starts: NVIDIA's libraries in `lib`, `nvidia.json`, and the layer `linux/steam/pictures.c` with its description in `share/vulkan/implicit_layer.d`. Nothing makes that folder yet, and no game has been tried. The same driver shows the screens, and its guard ends it when it stays above 360 W for five seconds, or at 85 °C (another `temp=` than 75 in `/system/linux/pass.cfg` counts instead). The screens go dark then.

**Games on a Windows drive in the same PC:** `drives` shows its number (`3.1` is the first thing on disk 3), `drives add 3.1` adds it, and from its next start on Steam has the libraries on it (a folder with `steamapps` in it, at most three folders deep). Steam sees these folders and nothing else of the drive. The drive is only read. What Steam and the games change or
delete goes to `/home/.games/steam/drives` instead and lies on top, so an update of a large game takes that room there, and Windows keeps its own version. Steam may want to check a game before it starts it. When the drive is not there, Steam does not hear of its library, and what was changed stays for the next time. What is under Windows' own
folders and `Users` is not looked through. New: no game out of such a library has been started yet. Files: `gamelib.c`, and "other drives" in `lxfs.c`; tests: `tests/host/gamelib_test.sh`, `tests/vm/gamelib.py`.

How it works: `lx.c` and `lxipc.c` answer the client's calls to Linux, `wl.c` has a desk of its own for it (number 2), and between `wl.c` and the client, which knows only X11, are [xwayland-satellite](https://github.com/Supreeeme/xwayland-satellite) and Xwayland from `games.img`: the first makes a window of its own out of each window for X11. The client asks for a container, which needs
namespaces; it is told that it is in one already, and gets Valve's own libraries straight from its folder. It sees `/home/.games` and nothing else of `/home`, and neither the processes of Firefox and Discord nor their shared memory. Tests: `tests/host/apart_test.sh` for that, `tests/vm/steamdirect.py`, `tests/vm/programwindows.py`, `tests/linux/ipc.c`, `fifo.c`, `seg32.c`, and all of it at once with `tests/host/lx_host`.

### The old Steam in a virtual PC

Until 2.15 `steam` started this one. It is not developed any further and will be removed. It is still there because the download of NVIDIA's files and `gpu look` need its Linux, and for who has games in it. It shares nothing with the new one: games and sign-in are not taken over. Only one of them runs at a time.

| | |
|---|---|
| `steam old install` | fetches the Linux that Steam runs in, from the release on GitHub (about 310 MB, checksum compared). Needs an AMD processor with virtualization switched on in the firmware |
| `steam old` | opens Steam in the STEAM tab, or comes back to it. The first time it fetches Steam from Valve (about 500 MB) and unpacks it, which can take several minutes; the tab shows how far it is. Firefox can stay open beside it, except after `browser how vm`: then both need the virtual machine, and it asks |
| `steam close` | ends Steam. Start+Q only puts it out of sight, and downloads go on |
| `steam report` | how it runs |
| `steam old trace` | as `steam old`, for a game that does not start: Proton writes down what it does. After the game has ended, `log why:` shows what went wrong. Games run slower this way |
| `steam old remove` | deletes it from this PC, and asks separately whether the games go too |

In a game:

- It gets the entire screen. **Start+F** goes to your windows and back. F1 to F12 belong to the game while it has the entire screen, and to sildenOS otherwise.
- **Playing with others** works like calls in Discord: Steam and its games may send datagrams (UDP) to servers and players in the internet, from port 1024 on, never to your own network, and only answers from those that they wrote to in the last minute come in.
- **Start+Q** asks the game to end, as the cross of a window does; Steam stays open. If it is still there after 5 seconds, sildenOS says so, and the same keys once more end it at once. Ctrl+Q goes to the game like any other key. What was not saved is lost then.
- An old game whose window has only one size keeps that size.

What to expect: the processor does all the drawing, so light games work and large ones are too slow. A lower resolution in the game helps most. Windows games run through Proton, which Steam
fetches by itself. Games with protection against cheating often refuse a virtual PC. Games in which the mouse turns the view are untested, and controllers do not work yet.

**Games on a Windows drive in the same PC:** `drives` shows its number (`3.1` is the first thing on disk 3), `drives add 3.1` adds it, and from its next start on Steam has the libraries on it (a folder with `steamapps` in it, at most three folders deep). The drive is only read. What Steam
and the games change goes to the disk of sildenOS instead, so an update of a large game takes that room there, and Windows keeps its own version. Up to four drives with NTFS. Where Steam does not start a game at once, it wants to check it first.
Games whose cheat protection refuses Linux, such as Valorant, do not run.

How it works: `src/kernel/vm.c` starts a small virtual PC with a Linux of its own (`/system/linux/kernel-steam`, `linux/steam.config`) and the image that `linux/steam.sh` makes (`/system/linux/steam.img`,
packages from Ubuntu, listed in `linux/steam-packages.txt`). Steam and the games are in `/home/.steam/disk.img`, which looks like 128 GB to Steam and grows with what is in it. Steam sees nothing of `/home`.
`linux/steam/games` notices when Steam starts a game and when it has a window, `linux/steam/progress` reads in its log how far its first start is (test: `tests/vm/steamslow.py`), `linux/steam/library` enters the libraries on other drives, and `linux/steam/init` puts the layer for changes over them (overlayfs). `update` brings a newer image when there is one; after an upgrade from a USB stick, type `steam old install` once more. When the firmware refuses to write the 310 MB to its own partition, the image goes to `/home/.steam/linux.img` instead (`tests/vm/steamput.py`). Test: `tests/vm/steam.py`.

### An NVIDIA card for Steam (new, still being tried)

For a desktop with an AMD processor whose own graphics shows sildenOS, and an NVIDIA card (RTX 20 or newer) beside it. sildenOS cannot use the card itself; it gives it to Steam's Linux, behind the processor's IOMMU, which keeps the card away
from the rest of the memory. **So far it was tried with an RTX 5080 for pictures (`steam old test`, further down), and otherwise with pretended cards.** Nothing of this runs until you allow it.

| | |
|---|---|
| `gpu check` | is this PC ready? Only looks: the IOMMU, which card draws which screen (by the firmware's name for it and by where the picture lies; one of them is enough to refuse the card), the parts of the card and their numbers, what is beside it, the files |
| `steam install nvidia` | fetches NVIDIA's own files from NVIDIA (525 MB, checksum compared), after you have accepted their licence |
| `gpu allow` | the card may be used, but only for `gpu look`. `gpu allow steam`: for Steam too, possible after `gpu look` has ended properly twice. `gpu forbid` takes both back |
| `gpu look [seconds]` | starts NVIDIA's driver on the card, sets the least power limit, and shows temperature, fan and power each second. No picture, no load. Esc ends it |
| `gpu stop` | ends every program that uses the card, at once |
| `gpu test ok` | tries the guard with a pretended card. `gpu test` alone lists the faults it can play. The real card is not touched |

Without `gpu allow` sildenOS only reads the card's temperature, as on any PC with an NVIDIA card.

**The guard.** Before any program may use the card, its power limit is set to the least that the card allows, and without that nothing starts. The fans are never touched: the card's own rule for them stays. Temperature, fan and power are read every second
and stand in the top bar, also during a game. At 75 degrees (`temp=` in `/system/linux/pass.cfg`, 40 to 80), or when a value is missing for 3 seconds, everything that uses the card is ended, and it stays so until the next start of Steam. sildenOS
watches too: when that Linux does not end the load within 3 seconds, says nothing for 6 seconds, or the card gets 10 degrees above the limit, that Linux is switched off, and after 30 seconds the PC (`gpu stay` stops that). When the card's own sensor
can be read past that Linux and agrees with it at the beginning, sildenOS looks at it as well. While sildenOS itself is busy, another core of the processor does the watching. If sildenOS hangs for good, the load is ended after a minute, and the firmware restarts the PC after 3 minutes, if its own clock still runs.

**A proper end.** The card is only given back when NVIDIA's driver has let go of it. That can take a minute: close Steam and wait. `log gpu` has "nvidia is out" then. If it does not happen, the card stays cut off, sildenOS does not use it again, and `reboot` switches the PC off instead of restarting it. Only
without power for 30 seconds does the card begin anew. At the next `gpu look` sildenOS asks whether that was done. While the card is in use, `update`, `tools install`, `stdfs setup`, `stdfs check` and `cores` wait until Steam is closed.

#### The first trial, step by step

Take an hour, stay beside the PC, and do not skip a step. **The stop rule stands above all others:**

> If anything smells, smokes, crackles or gets loud: switch the PC off at the switch on its back, and pull the power cord. Do not wait for sildenOS.
>
> If sildenOS says that the card was refused, that the load was ended, that nobody looks after the card, or that it was not given back, or if the log has the word `WPR2`: type `poweroff`, wait until the PC is off, switch it off at its back too, and wait 30 seconds.
> Do not try again on the same day. After the next start `log last` shows what happened: find out why first.

1. **The plug.** Switch the PC off and pull the power cord. Look at the card's own power plug, at the card and at the power supply: pushed in all the way, no gap, not bent close to the plug, nothing brown or melted. No guard can see this plug, and none can see the temperature of the memory chips.
2. **The cable of the monitor.** No monitor may be connected to the NVIDIA card. The monitor belongs to the connector of the processor's own graphics, on the board.
3. **Quiet.** Switch on. Save your work, close Steam and Firefox, and let no update and no copying run. Whoever wants help from Claude Code: `claude connect` in a second terminal, then it can read the log during all steps, and after a restart what came before it.
4. **Try the guard without the card.** The Linux of the old Steam has to be there (`steam old install`). Type these one after the other: `gpu test ok`, `gpu test hot`, `gpu test hang`, `gpu test silent`, `gpu test crash`, `gpu test core`, `gpu test blind`. Each has to end by itself or with Esc after "The load was ended". When a countdown of 30 seconds comes, let it run out: for a pretended card the PC stays on.
5. **The two that end the PC.** `gpu test silent really` has to switch the PC off after about a minute. Switch it on again. `gpu test freeze` makes sildenOS hang on purpose, and the PC has to restart by itself within a minute. **If one of the two does not happen, stop here:** then sildenOS could not switch this PC off in an emergency.
6. **Is the PC ready?** `gpu check` has to say "This PC is ready". What it misses, it names. `steam install nvidia` fetches NVIDIA's files.
7. **Allow it.** `gpu allow`, without `steam`. Read the lines it shows: `device=` must be the NVIDIA card. Then `y`.
8. **The first look.** `gpu look 60`. Watch the fans and the numbers. Fans that stand still are normal for a cool card. Expect 30 to 50 degrees and about 10 to 40 W. More than 60 degrees without load is wrong: press Esc, and follow the stop rule. Note the first and the last temperature, and whether
   the line above the numbers says that sildenOS looks at the card's own sensor too. The end is only good when `log` has "the driver has let go of the card" and "the guard ends".
9. **The second look.** Once more `gpu look 60`, without a restart. It shows whether the card can be started again after a proper end. If it is refused now, the stop rule holds.
10. **The limits.** `log` has lines that begin with `card:`: the temperature at which the card slows down and switches itself off, and its least and greatest power. Keep them.
11. **Another day: Steam.** Switch the PC on, `gpu allow steam`, `steam old`. First a small, old game for five minutes, with the values in the top bar in sight. Below 70 degrees all is well. Close Steam with `steam close` and wait for "Steam is closed". Only then longer, and only then something heavier.

After each step that went wrong, the first question is not how to get past it, but why it happened. `gpu forbid` ends the trial at any time.

Steam's Linux takes its memory at once when it gets the card: half of the PC's at most, and an eighth of all memory stays free. `mb=` in `/system/linux/linux.cfg` sets another size.

The monitor on the card stays dark. If the firmware shows a picture there, the card is not free: pull that cable before the PC is switched on. Files: `src/kernel/gpu.c`, `src/kernel/pass.c`, `linux/gpu/`, `linux/README`. Tests: `tests/vm/gpu.py`, and `tests/linux/gpu_end.py`, where a stand-in for the driver has to let go of the card.

**Pictures of an NVIDIA card (tried with an RTX 5080: `steam old test`, 60 pictures a second):** no screen is plugged into a card that Steam's Linux gets for itself, so its pictures have to be copied to ours. `linux/steam/pictures.c`, a layer between the game and the driver, does that for everything
that draws with Vulkan, which is also what Direct3D becomes in Proton: the card copies each finished picture into memory that it shares with the X server. Where the driver refuses that memory, the processor copies too. It is on by itself when NVIDIA's driver is loaded; without a card nothing changes.
At most 60 pictures a second. OpenGL is still drawn by the processor, and NVIDIA's frame generation, Reflex and HDR are not there. A line in `/system/linux/linux.cfg` chooses: `append=pictures=copy` and `append=pictures=plain` are slower and ask less of the driver, `append=pictures=off` is NVIDIA's own way,
and `append=pictures=1` takes the layer without a card too. OpenGL is still drawn by the processor with the card, Vulkan (and with it DirectX through Proton) by the card. Tests: `tests/host/pictures_test.sh` (also with `32`), `tests/vm/steam.py pictures`, and
`tests/vm/steam.py torment` (two programs whose windows change, disappear and which are killed; needs an image with test programs: `D3D=<folder> linux/steam.sh`). Steam's own overlay lies above the layer, so it is in the pictures.

### NVIDIA's driver inside sildenOS, without a Linux (being made)

The aim: a monitor on the NVIDIA card's own connectors shows sildenOS. **That works on a real RTX 5080, with two monitors at once.** NVIDIA's core driver (their open kernel modules, version 620.73.04) runs in sildenOS itself, can take the card, read its name, temperature and power, and give it back.
**`gpu native look 5` has run once on a real RTX 5080 and ended properly** (32 degrees, 46 W); and `gpu native screens` has shown the desktop on one over HDMI, 1920x1080 at 144 Hz, for two minutes. and 5120x1440 at 240 Hz over DisplayPort (31 degrees, 32 W). Two screens at once and other sizes have only been tried with pretended cards.

| | |
|---|---|
| `gpu native` | the driver starts and ends, without a card |
| `gpu native test ok` | the way with a card that is only pretended, without NVIDIA's driver. `gpu native test` alone lists what can go wrong on purpose. The real card is not touched. `gpu native test still really` ends with switching off the PC, as for a real card |
| `gpu native look [seconds]` | the real card: start, values, end. 10 seconds without a number, 60 at most. Esc ends it |
| `gpu native screens` | the screens on the card's own connectors show sildenOS: "Screens on the NVIDIA card" below |
| `gpu native auto on` | they do so by themselves when the PC starts. `off` stops that |

The driver, `/system/firmware/nvidia/driver.snv`, comes with sildenOS (`tools/nvidia-driver.sh` builds it from NVIDIA's open source; its licence lies beside it) and is not even loaded when there is no such card. It needs two programs that the card itself runs, `gsp_ga10x.bin` and `ucodes_ga10x.bin`. They belong to NVIDIA and are not part of sildenOS: `steam install nvidia` takes them from Steam's disk to `/system/nvidia`, also when NVIDIA's files were installed before.
sildenOS compares their checksums before each use. The card must be allowed (`gpu allow`), and all that `gpu check` asks for has to be right. So far only cards with the chip GB203 are let through (RTX 5080, RTX 5070 Ti).

**What the card may reach.** The IOMMU's table for it is empty at first. Page after page is entered when the driver asks for memory for the card, and taken out again. Its interrupts are switched off: the driver looks for itself. The driver may write to the settings of its own card only, and not move its windows there.

**The guard** is on a processor core of its own, begins before the driver, and never asks the driver for anything. It ends the look at the limit of `temp=` (75 degrees), at 150 W, when no temperature came for 3 seconds, or when sildenOS itself does not go on for 10 seconds (45 while the card shows sildenOS, two and a half minutes during `update` and `tools install`). When the driver does not end within 8 seconds,
crashes, or the card gets 10 degrees above the limit, the guard cuts the card off: it may ask for no memory any more, and its table is empty. The PC is switched off after 30 seconds then (`gpu stay` stops that), because nobody looks after the card. Before the card's own processor runs, no temperature can be read from these cards.
So the start may only take 10 seconds, then the end is asked for, and after 15 the card is cut off. When the card gives no values for its power, the look says so and only watches the temperature; screens on the card are ended after 10 seconds without them.
When sildenOS hangs for good, the firmware's clock restarts the PC after a minute, and the guard does so after 90 seconds if that does not come. Ctrl+C and Esc end the look properly. `gpu native test broken`, `alone` and `freeze` try the last ways out.

**What it cannot do:** lower the power limit. The open driver only reads it; NVIDIA's own program for that needs a Linux. The card is without any load during the look, and the 150 W are watched.

**For a first look with the real card** all that stands under "The first trial, step by step" above holds here too, with the same stop rule. `gpu look 60` has to have ended properly on this PC before. Then: switch the PC off, pull the monitor's cable from the NVIDIA card, switch it on, `steam install nvidia` (it copies the two programs),
`gpu native`, `gpu native test ok`, `gpu native test hot`, `gpu native test still`, restart, `gpu native test still really` (the PC has to switch itself off), switch it on, answer the question, and `gpu native look 5`. It is good when it says "The card was given back". `log nvidia` and `log pass` have the rest.

Files: `nvidia/` (`card.c` is the card, `glue.c` the rest that the driver asks for), `src/kernel/nv.c`, `src/kernel/pass.c`. Tests: `tests/vm/native.py`, `tests/vm/native_card.py`, `tests/host/nvidia/card.sh` (NVIDIA's real driver with a pretended RTX 5080), `tests/vm/gpu.py files`.

## Wi-Fi

`wifi connect` scans, lists the networks and asks for the password (hidden). The network is saved (as its key, not
the password) and joined at every start. `wifi` shows the state, `wifi scan` lists networks, `wifi off` / `wifi on`,
`wifi forget`, `wifi country XX` (radio rules, default NO). Wired and USB connections are used first when present.

**Speed:** up to Wi-Fi 6 (802.11ax) with two streams on 80 MHz, 1200 Mbit/s on the link; ac and n where the access point has no more. Frames come and go in
bundles (block ack, up to 256), and are put in order again (`src/kernel/wifi_fast.h`). `wifi` shows what is in use. A network that refuses the newest standard,
or where nothing gets through within 20 seconds, is tried with the next older one. `wifi standard ax | ac | n | old` sets the newest to use (`old`: 802.11n on
20 MHz without block ack, as before 1.92); it is kept in `/system/wifi.cfg`. 160 MHz, 6 GHz and WPA3 are not there yet.

**Hidden networks:** `wifi connect <name>`, or `wifi connect` and then `h` (or the number of a `(hidden)` line) and the
name. The name must be exact, also capital letters. The card then asks for that name on every channel. On radar channels
(52-144) it may only listen, so there the name is tried on the hidden networks heard. A hidden network is saved as
hidden; from then on the laptop sends its name out whenever it looks for it, as every system does.

- Works with WPA2-Personal (CCMP) and open networks, with two streams. 5 GHz channels 36-165 (149-165 at 25 mW, as Norway allows).
  WPA2/WPA3 mixed networks work through their WPA2 side. WPA3-only, protected-management-frames-required,
  enterprise (802.1X), WEP and WPA1 networks are refused with a message.
- Every step goes to `/system/wifi.log` on the boot disk
  (`wifi log` shows it). If the card stops the start, the next start skips Wi-Fi; `wifi on` tries again.
  Starting the card and joining go on in the background. `log` has a line "slow: ..." for whatever held up keys and the screen for a tenth of a second.
- The card runs MediaTek's firmware from `/system/firmware` (`assets/firmware/mediatek`, redistributable, see its licence).
- Tests without the card: `tests/host/wifi_test.sh` (finding and joining, hidden networks too, with a pretend card and access
  points), `tests/host/wpa_test.sh` (crypto test vectors), `tests/host/wpa_handshake.py` (4-way handshake against
  an access point written in Python, needs python-cryptography), `tests/host/mt7921_layout.c` (message layouts against mt76).

## Bluetooth
Keyboards and mice, both the older kind (BR/EDR) and Low Energy. Written for the MediaTek MT7921 (USB, inside the Lenovo Yoga 6 13ABR8) and its relative MT7902; ordinary sticks that need no program of their own work the same way.

| | |
|---|---|
| `bluetooth add` | looks around for ten seconds and lists keyboards, mice and headphones in pairing mode; a digit chooses one. For most keyboards a number appears, to be typed there, then Enter |
| `bluetooth` | what is paired, and whether it is there |
| `bluetooth connect`, `connect 2` | calls the headphones that are paired, or number 2 of the list; others that are connected are let go first |
| `bluetooth disconnect` | lets the headphones go, until you call them or they come by themselves |
| `bluetooth remove 1` | forgets one |
| `bluetooth off`, `on` | nothing is started until it is on again |
| `bluetooth window` | the window, as Start+K |
| `bluetooth report` | the chip, the USB ports that were looked at, and counters. For a photo |

- **The window**: Start+K, or the sign in the top bar, which is dark while the chip rests and bright when something is connected. Up and Down choose, Enter does it, Del twice forgets
  a device, Esc stops a pairing or closes the window. It may be closed while something is being paired; a notification says how it ended (`src/live/bluetooth.wren`).
- What is paired comes back by itself, also after a restart. Once a chip has worked on this PC it starts with the PC, behind the splash screen: finding it can mean calls into the firmware that hold up everything until they are done, and
  there nobody is disturbed by that. Its program comes in small pieces in the background, and nothing waits for it. A PC without a chip is not asked again. A start that never ended is not tried again by itself: then Bluetooth is off, and a
  notification says so (`state=trying` in `/system/bluetooth.cfg`). `log bluetooth` shows how long the start took and for how long it held up everything else at most; whatever takes longer than 60 ms has a line of its own ("held up for").
- The firmware of some PCs never speaks to the chip. Then sildenOS takes the USB controller over with a driver of its own (`src/kernel/xhci.c`), and
  gives it back when Bluetooth is switched off or the chip is not there. A controller where something is in use already, a dock with its
  keyboard, mouse and drives for example, stays the firmware's: sildenOS then uses the chip beside it, with rings and memory of its own, and only for a few orders (a place, a number, the pipes) pauses the firmware's ring of orders and lets
  the controller return to it. If anything there looks different from the xHCI standard, nothing is changed and you are asked to unplug the dock; if it goes wrong, the firmware starts the controller anew, which brings all of it back.
  When a dock is plugged in at a controller that sildenOS has for itself, the firmware gets it back at once, and Bluetooth comes back beside it after some seconds. A controller without the chip is looked at once, and again when something
  else is plugged in there. Tests, in a build with `-DBT_OWN=16`: `tests/vm/bluetooth.py own`, `dock` and `vain`.
  Where the firmware does know the chip, its driver may be slow (on one desktop PC 5 ms for each question, during which everything stands still, so 21 s for the program), or say that it listens for the chip's data and then never bring any. The first is
  measured, the second noticed after a second and a half. Then sildenOS' own driver takes over the chip's pipes, beside the firmware's (`xhci_lend()`), and gives them back at the end. Where the controller does not allow that, the program goes the slow way, with turns for
  everything else, and the data is fetched (`btusb_deaf()`). Tests: `tests/vm/bluetooth.py lend`, `deaflend` and `deaf`, each for a build of its own. `log bluetooth` has the times.
  Firmware may have AMD's IOMMU on (the Yoga 6 has): then the controller knows memory by other addresses, which are looked up in the IOMMU's tables, only reading (`dmawalk.h`, test `tests/host/dmawalk_test.c`). Memory of our own, both of whose addresses are known, is the proof that this works; without it nothing is touched.
- Headphones and speakers (`sbc.c`, and AVDTP in `bluetooth.c`): AirPods are in pairing mode when their light blinks white (AirPods Max: hold the noise control button). While they are connected, all sound goes to them at 44.1 or 48 kHz in SBC, about 330 kbit/s, and
  the sound chip is left alone. They have their own volume, `headphones=` in `/system/sound.cfg`. sildenOS calls them when it starts, one pair after the other if there are several, twice, and four times after the line broke. If a phone holds them, disconnect them there first. Headphones that refuse their channel for the sound, let sildenOS wait, ask for it at the same moment or hang up are asked several times, then once more from the start; if that is in vain it says what stood in the way, they stay paired, and are called again a little later. After five seconds of silence the stream pauses, to
  save their battery. `bluetooth report` shows what was agreed on, packets sent, gaps (the PC was too slow), waits (the air was too full), and how often they were asked to start or refused.
  They may take their time to start: a late yes counts, and after three refusals or three questions without an answer the channel for the sound is made anew, once per connection. What is heard is about 0.2 s behind what is sent, so programs for Linux may be that much further ahead (`live_late()` in `audio.c`).
- Volume and buttons of headphones (AVRCP 1.6 in `bluetooth.c`): if they set their volume themselves, sildenOS tells them how loud, and turning the wheel on them moves the volume here. The sound goes to them at full level
  only after they have said yes to a volume from here, so nothing is suddenly loud; all others get it made quieter here, as before. Play, pause, stop, louder and quieter on them work for what `play` plays. Tested with headphones written
  in Python, and sound and wheel with real AirPods Max; other real ones may do some of it differently.
- Their microphone is off until you switch it on, for each pair, in the window DEVICES (or `devices on <number>`). Even then nothing listens and the sound stays in the good quality, until a program really records. Then the headphones go over to
  a call: sound and microphone share one link of 16 kHz (mSBC), or 8 kHz with old ones, in mono. When the last program stops listening they go back by themselves, and music goes on. That is so on every system, as the good way (A2DP) goes in one direction only.
  How it works (HFP 1.7, sildenOS is the phone): `bthands.h` finds the headset's line for calls (SDP, RFCOMM), answers its orders and agrees on the codec; the link itself (eSCO, or SCO) is tried in the ways the standard names, the best first. `btvoice.h` cuts
  the voice into packets and fills lost ones from the sound before; `sbc.c` has mSBC. The voice goes over the chip's second USB interface at a fixed pace (isochronous, `xhci_voice()`), which firmware cannot do at all, so sildenOS' own driver takes the
  chip over for it. If nothing comes in after three seconds the next way is tried, and in the end it says so. `log bluetooth` shows every order of the headset and the numbers of each call, `bluetooth report` those of the one that runs.
  Tests: `tests/vm/bluetooth.py talks`, `talks2` (both with `-DMIC_TEST` in `src/build.lst`) and `talkown` (`-DMIC_TEST -DBT_OWN=16`), `tests/host/msbc_test.sh`, `tests/host/voice_test.sh`. Tested only with a headset written in Python so far.
- Only what is paired gets in, and nothing counts as a key before the line is encrypted. Keys for that stand in `/system/bluetooth.cfg`; like Wi-Fi's they are readable for whoever has the disk.
- Keyboards: a few media keys work: louder, quieter, mute.
- Test: `tests/vm/bluetooth.py`, with a chip, keyboards, mice and headphones written in Python (what these hear is decoded by `sbcdec`, from sbc-tools) (needs python-cryptography and a QEMU with usb-redir), `tests/host/btcrypt_test.c` with the examples of the standard, and
  `tests/host/bluetooth_fuzz.sh`, where chip, devices and headphones say anything at all.

## Mouse and touchpad

The pointer is an arrow in one solid colour, the accent colour of the theme (the picture is in `src/kernel/screen.c`). It
is hidden until the touchpad or a mouse moves it, and any key hides it again. In FILES and
in the editor's file list a click selects and a double click opens; in the editor a click puts the cursor there; in WEB a
click follows a link, presses a button or starts typing in a field, and a click on the address bar types an address.

**Copy and paste.** Drag over text to highlight it, or double-click a word; in the editor also with Shift and the arrow
keys. Ctrl+A highlights everything in the editor, and in the terminal the line you are typing: then type to replace it, Backspace to
delete it, Ctrl+C to copy it, Ctrl+X to cut it. This works in every tab: the terminal and the editor highlight their own text, also beyond
the edge of the screen, the other tabs what is on the screen.

In the line that you are typing in the terminal, and in the fields of the search window and the calendar, Ctrl with the left and right arrow goes a word at a time, Shift with them, or with Home and End, marks, and Ctrl+Shift marks by words. Ctrl+Backspace (or Ctrl+W) deletes the word before the cursor, Ctrl+Del the one after it; what you type or paste, and Backspace and Del, take what is
marked away. Ctrl+X cuts it, Ctrl+C copies it, Ctrl+Z goes back. A path goes piece by piece. Programs for Linux hear the same keys as from other terminals. Tests: `tests/host/term_test.sh`, `tests/host/wordkey_test.sh`.

| | |
|---|---|
| Ctrl+C | copies what is highlighted. With nothing highlighted: stops a program (terminal), copies the line (editor) or the file (FILES) |
| Ctrl+X | cuts (editor, FILES, and the command line after Ctrl+A) |
| Ctrl+V | pastes: into the command line, the editor, the address bar or a field, or the copied file into the folder |
| Ctrl+Z | takes back the last change: command line, editor, address bar and fields; in FILES a rename, copy, move or new folder, and a deletion in /home or /src |
| right click, two-finger tap | a menu with COPY and PASTE |

Several lines pasted into the command line become commands separated by `;`, and nothing runs before you press Enter.

**Touch screen**, as on a phone, without a pointer:

| | |
|---|---|
| tap | click. In FILES the first tap selects, a second one opens |
| swipe | the page follows the finger and glides on |
| rest | highlights the word; move on to highlight more; lifting shows COPY and PASTE |
| two fingers | pinch for larger or smaller text, or scroll |

Touch screens on I2C (as in most laptops) are read directly, with every finger. For others, sildenOS uses what the PC's
firmware tells it: one finger at a time, so no pinching. `mouse` shows which it is.

- **I2C touchpads** (most laptops since about 2015, the Yoga 6 13ABR8 included): found through ACPI, read over the
  AMD DesignWare I2C controller. A precision touchpad is asked to report every finger; if it refuses, it is used as the
  simple mouse it pretends to be. `mouse` says which. Many laptops (Lenovo, AMD) switch their touchpads on in ACPI only
  for a modern Windows, so ACPI is told so first (`\OSTP`), and devices that still count as switched off are asked
  directly. It starts about three seconds after the login or the prompt appears; `mouse log` shows what it found, step by step (also in
  `/system/touchpad.log`), `mouse log all` the last movements too.
- **Taking over from the firmware.** Laptops with a mouse pointer in their setup screens (the Yoga) read the touchpad and
  the touch screen themselves, and do not always stop when asked. So sildenOS does not ask: it puts its own functions
  into the firmware's I2C table (`EFI_I2C_MASTER_PROTOCOL`), and the firmware's mouse driver hears "nothing to report".
  Such a driver may read for as long as the device signals that it has something, with everything else standing still. So
  whenever it asks, the device is read at once, for sildenOS, and is quiet; the clock interrupt does the same if nobody asked. If the
  firmware goes round in circles all the same, it gets its bus back within a third of a second.
  A bus on which sildenOS gets nothing going is given back at once, with the settings it had, and works as a simple
  mouse again; so do both after `mouse touchpad off`.
- **Which bus is which** is told only by the device that the firmware asks for. Up to 1.9 a guess from memory next to the
  firmware's tables was used too; on the Yoga it was wrong now and then, the touchpad's bus went back to the firmware while
  it was in use, and the pad went silent. A bus that is not known for certain is now kept.
- **A touchpad that goes silent is started again**, up to ten times without a movement in between. `mouse touchpad on` does
  it at once. Bus settings that somebody else changed are put right before the next transfer.
- **The firmware's touch drivers are ended first**, by taking their bus away (`DisconnectController`), and the interrupts of
  the two signal lines are switched off; the above is for drivers that stay all the same. `mouse touchpad off` starts them again.
- **The firmware insists on the touch screen while it is being started**: it keeps it for the moment, and sildenOS asks again after 4, 8, 15, 30, 60 and
  120 seconds. Until then a finger works through the firmware, one at a time. `log touch:` says when it was taken over, `mouse log` what the firmware asked for.
- **The black box** (`src/kernel/blackbox.c`): if everything stands still while the touchpad is used, a red box says after 5
  seconds where the processor is, who called, and what the firmware asked for last. During the very first touches
  on a PC a line at the top of the screen says what is being done; it goes away after 3 seconds.
- **On by default.** The touchpad and the touch screen are on unless you type `mouse touchpad off`; that is remembered until
  `mouse touchpad on`.
- **If it freezes at the first touch:** switch the PC off and on. Every new version counts as unproven until fingers were
  on the pad for 3 seconds. If the PC is switched off hard before that twice in a row, or a start stops while the touchpad
  is being started, this version leaves both devices to the firmware and says so; the next version tries again.

| Fingers | |
|---|---|
| one moves | the pointer |
| one taps, or presses the pad | click |
| one taps and drags at once, or the pad is held down while a finger moves | highlights text |
| two tap, two press, or one presses at the bottom right | right click: COPY and PASTE |
| two move | scroll: the text follows the fingers pixel by pixel; let go while moving and it glides on, a touch or a key stops it |
| two apart or together | larger or smaller text, everywhere: the screen follows the fingers, and ends at the nearest size (in steps: Ctrl with + - and 0, or Ctrl and a mouse wheel) |
| three to the left or right | the next workspace, or the one before; also on the touch screen |

A palm is no finger: what lands while you type does nothing until it is lifted (or goes 8 mm afterwards), nor does a touch alone at the
edge (6 mm at the sides, 2 mm at the top) until it comes further in, nor what the touchpad itself calls a palm. Pressing the pad down always counts.

Scrolling is "natural": the text follows the fingers. `mouse scroll classic` turns it round, `mouse scroll 15` makes it
faster (1-40, 10 is normal). A mouse wheel is not turned round. `mouse gestures off` goes back to the simple mouse mode.
The text sizes are 14 to 40 pixels (`font`), the chosen one is kept. What counts as a tap, a scroll or a pinch is in
`src/kernel/gesture.c`, with the numbers at the top. On a web page, pinching (or Ctrl with + - 0) changes the size of the page only,
around the pointer. `mouse save` writes the last half minute of finger movements to `/home/fingers.txt`, `mouse play <file>` plays
them back: the way to show what goes wrong.

**Smooth scrolling** works in TERMINAL, FILES and EDITOR, for the touchpad, the touch screen and the mouse wheel. When
the fingers are gone the text goes on to the nearest whole line, since everything there is made of characters (web pages are
made of pixels and stop anywhere).
Programs can have it too: `Screen.scrollBegin(x, y, w, h, top, lines)`, draw the lines from one above to one below the
area, `Screen.scrollEnd()` (C: `scroll_begin`, `scroll_end`); the keys `wheelup` and `wheeldown` still say when `top`
changes. Without that a program scrolls by whole lines, as before. `video` tells how long a picture takes.

- **PS/2 mice and touchpads**, with the wheel, when `keyboard own` is on (the default). Hold the middle button and move: that scrolls, as on a ThinkPad with the TrackPoint.
- **Synaptics touchpads on the PS/2 port** (ThinkPads; `src/kernel/synaptics.c`), version 7.5 and newer, with the same gestures as those of newer laptops, and the TrackPoint and its buttons behind them. `mouse` shows what was found.
- **USB mice**, if the PC's firmware has a driver for them (many do not).

`mouse` shows the state, `mouse speed 1-40` (default 10) sets the speed, `mouse follow on` gives the keys to the window that the pointer comes into, without a click (also SETTINGS, Mouse and touchpad), `mouse off` hides the pointer,
`mouse touchpad off` / `on` switches the touchpad driver, `mouse firmware off` ignores pointing devices driven by the
PC's firmware. If the firmware reports the same touchpad too, its copy is ignored by itself.

Starting the touchpad runs some of the laptop's own firmware code (ACPI). Such code may wait for hardware forever;
sildenOS gives up on any piece that runs longer than 1.5 seconds. The top bar names
the step that is being done, and the log is written before each step. A step that does not end is stopped after some seconds,
also when it is the PC's own firmware that hangs: then everything else goes on without the touchpad, or, if the firmware
cannot be freed, the PC restarts by itself without it. `mouse log` then says where it was; `mouse touchpad on` tries again.
Programs get clicks as keys: `click`, `doubleclick` (after a `click`), `rightclick`, `wheelup`,
`wheeldown` (`Sys.scrollLines` says how many lines), and `paste` (the text is in `Sys.clipboard`), with the cell in `Sys.mouseX` and `Sys.mouseY` (C: `K_CLICK`... and `os()->mx`, `my`).
`Screen.hotspot(x, y, w, h, "f2")` turns a click on an area into a key (C: `hotspot()`).

Text cursors stay solid while keys are pressed, so they can be followed while moving, and blink once you stop.

Tests: `tests/vm/mouse.py` (PS/2 and USB mice in the emulator), `tests/vm/hang.py` (firmware code that never finishes, in
the emulator; `--acpi file.aml` adds such tables to `run.sh`), `tests/host/touchpad_test.sh` (the touchpad driver against
pretend ACPI tables, I2C controller, touchpad and firmware driver, since the emulator has no I2C touchpad; needs iasl from
`acpica`), `tests/vm/takeover.py` (with `tests/vm/fakefw.c`, pretend laptop firmware that keeps using the I2C buses),
`tests/vm/live.py` (a kernel with pretend I2C hardware, fingers on it, and five kinds of firmware that is in the way),
`tests/host/gesture_test.c` (pretend fingers), `tests/host/synaptics_test.c` (a pretend touchpad of a ThinkPad), `tests/host/gesture_feel.c` (how scrolling feels, in numbers), `tests/vm/zoom.py` (text sizes), `tests/vm/scroll.py` (smooth scrolling, measured in pictures), `tests/vm/splash.py` (the start and the zoom, in pictures), `tests/vm/selecting.py` (copy and paste), `tests/vm/touch.py`
(fingers in the running system: `mouse play <file>` plays them back).

## Files and aliases

`F2` is the file manager; your own files belong in `/home`.

- It begins with **the drives**, each with the number of its disk, the same one as in `disks` and `drives`, and what disk that is. Disks of which nothing is open are there too: your files (`/home`), the system, drives in this PC that you added (`drives add`) and USB drives, each with a bar that shows how full it is; yellow from 80 %, red from 92 %. Enter or a double-click opens one, Backspace in its first folder or `P` goes back to them.
- **sildenOS** among them opens `/drives/sildenOS`, with its two partitions as they are: `STDfs` (your files, `/src`, the source of new snapshots, the trash) and `FAT32` (the boot manager, the kernels, the settings, the large images). They are only for looking and copying out; change things in
  `/home`, `/src` and `/system`. **S** opens `/`, where both are one.
- **`G` changes between a list and folders** with a picture for each thing. sildenOS remembers it. All else is in the menu: `M` or the right mouse button.

**Logs** do not fill the disk. sildenOS's own always have the same size. Those of programs (files such as `.log` and `.dmp` and folders called `logs`, in the hidden folders of `/home`) are counted ten minutes after the start and every six hours. When they are larger than 20 GB together, the oldest are deleted, but none that was written to in the last day.
`logs` shows how much they take and the largest ones, `logs limit 5` sets another limit in GB. Chats with Claude Code count, but are never deleted, and nothing is in your own folders. If that is not enough, a notification says so. The code is `src/kernel/logs.c`.

`alias ll="ls /home"` makes a command that is kept after
restarts (in `/system/aliases.cfg`), `unalias ll` removes it. `;` separates commands, `command > file` saves what it prints and `>>` adds it to the end.

## STDfs, the file system of /home

`/home` and the trash can be on a partition of their own with STDfs, the Silden Technology Drive file system. On a disk of more than 34 GB the installer does that by
itself. A system that was installed before 1.77 has `/home` on FAT32, and the rest of a larger disk is unused:

| Command | |
|---|---|
| `stdfs setup` | makes the partition in that unused part, copies `/home`, compares every file, and restarts. It asks first. The old folder stays as `/home-before-stdfs` |
| `stdfs` | how large it is, how much is free, whether damage was seen |
| `stdfs check` | reads everything and compares all sums |
| `stdfs speed` | writes and reads 256 MB and 300 small files, in `/home` and on FAT32 |
| `stdfs tidy` | deletes the old copies of `/home` and `/src` on FAT32. It asks for each |
| `stdfs on` | opens `/home` in safe mode, or tries again when it could not be opened |

How it works (`src/kernel/stdfs.c`, about 360 lines; `src/kernel/home.c` puts it in its place):

- **Nothing is written over what is in use.** Changes go to free blocks; a new head, the last thing written, makes them count. The drive is told to write its cache before and after. So after a power cut
  there is the state before or after a change, never something between, and no repair at the start. Changes are made certain a second after the last one, or at once when a program asks for it.
- **Every block has a sum** (CRC-32C), of files as well as of the index. A block that comes back wrong is an error, not wrong data; `log` names it.
- One index (a B+ tree) holds all: names, files, what is in small files, which blocks are free. Files up to 1 KB lie in it. A large file is a few long pieces, read straight into the program's memory.
- The heads are there sixteen times, at both ends; the map of free blocks twice.
- Names keep their upper and lower case, but `Note.txt` and `note.txt` are the same file, as on FAT32.

**The source is there too, since 2.26.** When `/home` is on STDfs, the first start of 2.26 copies `/src` there, compares every file, and uses the new place from then on. No partition changes. The source of each new snapshot (`/system/snap/<name>/src`) goes there as well; the paths
stay the same. On FAT32 stay the boot manager, the kernels, the settings, the password and the large images, because the boot manager and safe mode read them before STDfs is open. The old `/src` on FAT32 stays too: a version before 2.26 looks for it there, and the boot manager may go back
to one by itself. `stdfs tidy` deletes it; `rollback` to such a version makes it again. `/system/src.cfg` says which copy has been taken over. When an older version or the USB stick has put another one on FAT32, that one comes to STDfs at the next start, and a different one that was there
is kept in `/home/before-move`. In safe mode, `stdfs on` opens the source. Without it, `rollback` still chooses the kernel, and `/src` stays as it is.

If it cannot be opened, sildenOS starts anyway, says why, and does not touch it. `/home` is then the old folder. Versions before 1.77 do not know STDfs: after a `rollback` to one, `/home` holds a note about it,
and the files are there again in a newer version. The system itself (`/efi`, `/system`, `/src`, Linux for Firefox) stays on FAT32, which is all that the firmware of a PC can read.
There is no encryption and there are no snapshots of `/home` yet. On Linux, `tests/host/stdfs_look.c` lists, reads and checks such a disk.

### NVMe drives, asked directly

The firmware's driver asks a drive for one thing at a time. `src/kernel/nvme.c` adds a pair of queues of its own to an NVMe drive and has up to 32 requests on their way at once; the firmware keeps the drive and its own queues.
At the start 24 places are read in both ways and compared. Only then is it used, and at first only for reading. After an error or a silence the same is asked through the firmware. A PC that stood still meanwhile starts without it the next time.

| Command | |
|---|---|
| `disk` | which drives are asked directly, how much came that way, and how long the slowest took |
| `disk test` | writes and reads 64 MB, both ways, in free room that STDfs lends for it; no file is there. Everything waits about two seconds for it. A small one (12 MB) runs by itself 25 seconds after the first start of a version, or with other drives |
| `disk own read` | reading directly, writing through the firmware. That is so at first |
| `disk own all` | writing directly too |
| `disk own off` | everything through the firmware. Each of the three counts from the next start on |

Test: `tests/host/nvme_test.sh`, with a drive that is only pretended.

### When the firmware refuses memory

sildenOS reads and writes disks through the firmware. A firmware may refuse (as it seems, on a desktop with 32 GB) to move data to and from a part of the memory, at once and with "not
supported" (error 3), although nothing is wrong with the disk. sildenOS (`src/kernel/disk.c`) therefore does what was refused once more through memory below 4 GB, for its own file system, the firmware's and
Steam's Linux. `log disk` shows the first twelve times. If it says "refused too", or `stdfs` names damage, the reason is another one, and the disk may be failing: copy what matters to
another one. After an error while writing, `/home` can only be read until the next start. Test: `tests/vm/highmem.py`.

## Swap space

What does not fit into the memory can go to the disk for a while. It is off until you switch it on, here or in SETTINGS (Power and cooling):

| Command | |
|---|---|
| `swap auto` | as much of the disk as is needed at the moment: nothing at first, more when memory gets short, and back to your files afterwards |
| `swap 8` | always 8 GB of the disk for it, now and after every start. 1 to 64 GB |
| `swap` | how large it is, what uses it, and how much was written and read since the start |
| `swap off` | brings everything back into the memory and gives the room on the disk back |

- **Who uses it**: Firefox and other programs that were made for Linux (`run`, `lx`, the terminals), and Steam: when it has a fixed size at the start of the Steam in the virtual PC (`steam old`), Steam's Linux gets a disk of its own for it, half of the room. With `swap auto` that one gets none.
  sildenOS itself always stays in the memory.
- **When**: only when the memory gets short. As long as there is enough, nothing is written, so the SSD does not wear out from it.
- **It is slower than memory**. It is good for tabs that nobody looks at. A program that needs more than there is, all the time, gets very slow. More memory is better.
- **`swap auto`** grows by 256 MB at a time while programs need it, up to about as much as the PC has memory. What was not needed for a minute goes back to your files. When the disk gets full, your files go first: it gives room back
  at once as far as the memory allows.
- When both are full, the program that uses the most memory ends, and a notification says which one. The rest goes on. That is so without swap space as well.
- It needs `/home` on STDfs (see above). At least 2 GB, and a twentieth of a large disk, stay free for your files; `swap` says how much it can have at most. `stdfs` counts its room as used.

How it works (`src/kernel/swap.c` and `src/kernel/pager.c`):

- **No file, no partition.** STDfs keeps free pieces of 1 MB out of use while swap space is on and says where they are (`stdfs_lend`). That is noted only in the memory. On the disk they are free room, so nothing
  about them has to be written, a power cut can damage nothing, and no snapshot, update or copy ever contains them. After a start the room is simply taken anew.
- **Encrypted** with AES-128, with a key that is made anew at each start and is never written anywhere. Each page has a sum in the memory, so that a page which comes back wrong ends its program and is never used.
- **Which pages**: private memory that one program has for itself and has not used for a while; the processor notes what is used. Pages of nothing but zeros are given up without writing. What came back and was not
  changed is not written again. Memory that programs share, also after a fork, files and page tables stay.
- **Growing and shrinking** (`swap auto`): STDfs lends more pieces while it runs. Before pieces go back, the pages in them that are still in use move to others: they are marked, copied by the main core, and the page tables
  are changed only for those that nobody touched meanwhile.
- Only the main core can use the disk. A thread that needs a page sleeps until the main core has read it, and the other threads go on. Pages go out through 12 MB of buffers.
- `MemTotal`, `MemAvailable` and `SwapFree` in `/proc/meminfo` are true. Some of the memory (a fourteenth, at least 256 MB) stays free, so that Firefox does not begin to throw tabs away.
- Not done: files in memory are not given back early, and memory that Firefox has already is not taken away for Steam's start.

Test: `tests/vm/swap.py`.

## Upgrading an installed system

`update` looks for a newer version on GitHub, shows what is new, and installs it after a `y`. The new version is the next snapshot (`update1`,
`update2`, ...): if it does not start, the PC goes back to the old one by itself, and `rollback <name>` does it by hand. Files, settings, aliases,
old snapshots and what programs have saved stay; the old source, with your own changes, goes to `/home/before-upgrade`. Everything is fetched and compared
with its SHA-256 sum before anything changes. Linux for Firefox (about 75 MB) is only fetched when it is another one than on the disk.

| Command | |
|---|---|
| `update` | look, and install if you say yes |
| `update check` | only look |
| `update notify off` / `on` | once a day sildenOS asks GitHub by itself and tells you when there is something new; it never installs by itself |

Another place than GitHub: a line `from=https://...` in `/system/update.cfg` (a folder with `latest/download/update.txt`, see `tests/vm/update.py`).

Without internet, from a USB stick:

Start the new version from USB and choose *Upgrade*. It becomes the next `updateN`; files, settings, aliases and old
snapshots stay, and the old source is copied to `/home/before-upgrade`.

## Tools for programmers

| | |
|---|---|
| `tools install` | fetches them from the release on GitHub (58 MB, checksum compared). They need the programs that come with Firefox |
| `tools` | which there are |
| `tools remove` | deletes them; what you made with them stays |

Then these are commands like any other: `git`, `gcc`, `g++`, `make`, `python3`, `ld`, `objdump`, `patch`, `ssh`, `scp`, `less`, `xorriso`, `sgdisk` and more. `lx` opens a shell in which all of them are there, with pipes.
They see `/home`, not `/src`. `python` is still the small MicroPython with sildenOS' own functions, `python3` is the usual one, without pip.

**Building sildenOS on sildenOS:**

    cd /home/projects
    git clone https://github.com/instab0rk/sildenOS
    cd sildenOS
    run build.sh
    python3 tools/release.py --pack my.pack
    update file my.pack

`update` brings newer tools when there are any. After an upgrade from a USB stick, type `tools install` once more. How it works: `linux/tools.sh` makes a second image, `/system/linux/tools.img`, that has only what the first one lacks;
`src/kernel/sqfs.c` lays it over the first. Firefox does not see it. The packages are Ubuntu's, listed in `linux/tools-packages.txt`. Tests: `tests/vm/tools.py`, and `tests/host/sqfs_test.c` compares every file of both images.

## A monitor
| | |
|---|---|
| `monitor` | the screens there are, and what they show |
| `monitor window` | a picture of the screens, to drag them about, choose the main one and what they show: also **Start+Shift+M**, and the group Screens in SETTINGS. What is chosen goes back by itself after 12 seconds, unless you press KEEP IT |
| `monitor beside` | each screen shows a workspace of its own, in its own resolution. `monitor beside left` (`right`, `above`, `below`) also says where the monitor stands, seen from the laptop; so does `monitor left` alone |
| `monitor 3 right of 2` | with several monitors: which one stands where (`left`, `right`, `above`, `below`). The numbers are in the list that `monitor` shows; 1 is the laptop. In the window a screen is dragged beside another one, or picked with its number and moved with the arrow keys. This is remembered for each monitor, so another desk has its own order (`/system/screens.cfg`) |
| `monitor main laptop` / `monitor` / `3` | which one is the main screen: there the login is, and the terminals after a start. While the PC is locked the others are dark |
| `monitor swap` | the workspaces of this screen and the next one change over |
| `monitor both` | the same picture on all of them. In a resolution that they share, if there is a good one; otherwise, and always with a monitor that sildenOS lit itself, it is made larger or smaller for the monitor |
| `monitor size` | the sizes each screen can have here, how many pictures a second it shows, and what the monitor lists. `monitor size 2 2560x1440` gives the second one another size, `monitor size 2 1920x1080@50` another rate too, where sildenOS drives the monitor itself (`monitor auto`). Everywhere else the firmware of the graphics card has a rate of its own for each size, and UEFI has no way to ask for another. The same choices are in `monitor window`. Code: `src/kernel/edid.c`, tests: `tests/host/edid_test.c`, `tests/vm/sizes.py` |
| `monitor scale` | only for screens on the NVIDIA card's own connectors (below): how a size smaller than the screen's own is shown. `monitor scale 1 bars` keeps its shape, with black bars where nothing is left (from the start), `fill` stretches it over the whole screen, `real` shows it at its real size in the middle |
| `monitor only` | only the monitor, in its own resolution; the laptop's screen is dark. Several monitors stay beside each other |
| `monitor laptop` | only the laptop's own |
| `monitor turn` | the laptop's own screen upside down, and back: for standing it up like a tent, or folded as a tablet. Touch turns with it, a monitor stays as it is. On a desktop PC: the monitor that the keys are on. Also **Start+T**, quick settings (Start+A, or a finger on its button) and SETTINGS; it stays that way after a restart. There is no keyboard on the screen yet. Test: `tests/vm/turn.py` |
| `monitor turn 2` | another screen upside down, and back: for a monitor that hangs that way. `monitor turn 2 on` or `off` says which. Also in `monitor window`, in the line Turned. It is remembered for that monitor, also when it is the only one or at another connector. Test: `tests/vm/sizes.py hang` |
| `monitor turn auto on` or `off` | the picture turns by itself when the laptop is folded (on from the start): in a tent it is upside down, as a tablet it goes by where down is, as an ordinary laptop it is always the usual way up. A turn by hand holds until the laptop is folded again. It asks the sensor hub in the keyboard controller (HID over I2C, ENES6243 in the Yoga 6: `src/kernel/hub.c`), the AMD Sensor Fusion Hub (1022:15e4) and the hinge of Lenovo's Yogas; `hardware` shows what they say, and `monitor turn report` what they said during the last changes, for a photo. Code: `src/kernel/fold.c`, test: `tests/vm/fold.py` |
| `monitor auto on` or `off` | on laptops with AMD Ryzen 4000 to 7030 sildenOS lights a monitor itself (`src/kernel/dcn.c`): one at up to 1920x1200, or up to three behind a dock or hub that can feed several over one cable (DisplayPort MST, `src/kernel/mst.c`), there at up to 3840x1600 and 300 MHz. When the cable is too slow for all of them, the largest gets fewer pictures a second or a smaller size. This happens at the start and when it is plugged in (on from the start). It comes back the way the screens stood last time. If the PC stops while that happens, or within 20 seconds after it, the next start leaves the monitor dark, the one after tries once more, and then it waits for `monitor find`. Test: `tests/vm/hotplug.py` |
| `monitor find` | tries one that stays dark, and says what came of every step. When that does not work, or on another PC, it asks first and then starts the firmware's graphics driver again: every screen goes dark for up to half a minute, and without Enter within 20 seconds the PC restarts |
| `monitor report` | what the graphics chip says about its connectors: what is plugged in, and where a picture goes (AMD Ryzen 4000 to 7030). A monitor or dock that stays dark is asked what it is. For a photo |
| `monitor dock` | which monitors a dock names, and how much of the cable each could have. The monitors go dark for a moment |
| `monitor turn watch` | for 40 seconds, writes down what changes in the hinge, the keyboard controller and the pins of the chip while you fold the laptop. The picture does not turn while it runs. For a laptop whose picture never turns; `monitor turn hub` prints what the sensor hub says about itself |

**A desktop PC** with two monitors shows them beside each other from the first start, the larger one as the main screen. Whether both light up is up to the graphics card's firmware.

Beside each other: the pointer goes over the edge where the other screen stands, and the keys go where the pointer goes. **Start+Tab** jumps there, **Start+O** changes
the two over. Each screen has nine workspaces of its own, and the numbers in its top bar are its own. Start+Shift+arrows take a window over to the other screen. When a screen goes off, its windows come to the one that stays, and go back when it is there again.

**Start+M** takes the next one: beside each other, only the monitor, only the laptop, the same on both. Apart from `monitor auto` on AMD, sildenOS has no graphics driver of its own: it draws where the PC's
firmware has lit a screen. So on other PCs a monitor at USB-C or HDMI should be plugged in when the PC starts, and when it is pulled out while it is the only one in use: Start+M. Tests: `tests/host/dcn_test.c` and `tests/host/mst_test.c` (a graphics chip and a dock on paper), `tests/host/hub_test.c` (the sensor hub), `tests/vm/monitor.py`, `tests/vm/screens.py`,
`tests/host/stretch_test.c`, `tests/host/dock_test.c` and `tests/host/dcn_test.c`.

### Screens on the NVIDIA card

With NVIDIA's driver inside sildenOS (see "NVIDIA's driver inside sildenOS" above; so far for the chip GB203: RTX 5080 and RTX 5070 Ti) the desktop can be on the card's own DisplayPort and HDMI connectors, each screen at its real resolution and rate. On a real RTX 5080 two screens have been lit so far, one at a time: HDMI, 1920x1080 at 144 Hz, and DisplayPort, 5120x1440 at 240 Hz. Everything else has only been tried with pretended screens.

| | |
|---|---|
| `gpu native screens` | takes the card and lights the screens on it, after a question. Then: what it does just now |
| `gpu native screens off` | the firmware's screens again, and the card is given back. When the firmware has no other screen, the PC starts anew for that, after a question |
| `gpu native auto on`, `off` | whether they come by themselves when the PC starts |
| `gpu native screens rate` | counts how many pictures a second each screen really gets |
| `gpu native screens test` | the same with a card and two screens that are only pretended (5120x1440 at 240 Hz and 1920x1080 at 144 Hz), painted small at the lower edge. `test hot`, `test crash` and others go wrong on purpose |

**By themselves, when the PC starts.** After you have kept a picture once (`gpu native screens`, then Y), the card's screens light up at every start, just before the login page. Without such a card in the PC nothing of it happens, the driver is not loaded, and the log says so (`log nvidia`). With one, 15 MB of memory below 2 GB are kept for the driver from the start on. Before it begins, sildenOS makes a note of it (`/system/nvidia/auto.cfg`).
When the PC stops during that, or within 20 seconds after it, or when the card is ended because something was wrong, the next start leaves the card alone and says so; `gpu native auto on` tries it again. So when you see nothing at all after a start: hold the power button within those 20 seconds, and switch the PC on again. Safe mode (S at the start) never touches the card.

**All monitors at the card.** None is needed at the motherboard. The firmware draws on the card then until sildenOS takes it over. There is no other screen to go back to in that case: when the card's screens end, for whatever reason, what is open is saved as for `sleep`, and the PC starts anew and leaves the card alone once. If the card was not given back properly, the PC is switched off instead.
When all monitors are switched off or pulled out, sildenOS waits for one to come back. This has been tried in virtual PCs only, so far.

**The way back.** With a cable at the motherboard's connector, too, that screen shows a notice while the card's screens are used. When nobody presses Y within 15 seconds, when the last screen is pulled out and not back within 12 seconds (some go away for a moment when they wake up), when the card gets too warm, or when the driver ends or crashes, the desktop is there again. Each screen is lit as it was chosen last.

**Sizes.** Each screen starts with the resolution it is made for, at its highest rate that the card accepts. `monitor size`, `monitor scale`, `res` and the Screens window change that, ask, and go back after 15 seconds without an answer. The screen's own timing stays; the card puts the smaller picture into it. 2560x1440 on a screen with 5120x1440 stands in the middle with a black bar of 1280 pixels on each side, at the full rate. What is chosen is remembered for each screen.
While the card shows sildenOS, Steam cannot have it: Steam starts without it, or `gpu native screens off` first. A screen at the motherboard and one at the card cannot be one desktop, and screens behind a DisplayPort hub are not found yet. Files: `nvidia/show.c`, `src/kernel/show.c`. Tests: `tests/vm/native_screens.py`, `tests/vm/native_auto.py`, `tests/vm/native_card.py lit`.

## Screen speed

`video` measures how long a full screen takes to draw. sildenOS writes to screen memory itself and makes it
write-combining, as Linux does. If the screen misbehaves, `video safe` goes back to the firmware's own (slow) way;
a start that crashes while switching goes back by itself. Safe mode in the boot menu also skips it.

## Snapshots

`snap` lists them, `rollback <name>` goes back, `F4` does both. Unsaved source is kept in `/home/before-rollback`.
A rebuilt kernel is on trial until its first key press. If it crashes or hangs twice, the boot manager returns to the
snapshot before it. While the splash screen is there (from when it appears, for about a second), `S` starts without live
files and settings (safe mode), and any other key opens the list of snapshots, where `S` does the same.
Snapshots cover the kernel and `/src`. They do not cover `/home`, your settings or the boot
manager (`upgrade` replaces that too, and keeps the old one as `/efi/boot/bootx64.old`).

They are in `/system`, with all else that sildenOS needs itself (settings, firmware, Linux). Before 1.68 that folder was
called `/silden`. The boot manager gives it the name that the chosen version knows, so older snapshots still start, and
programs may say either name.

## Desktop

Everything is a window: the terminals, files, the editor, Firefox, programs. The windows of a workspace fill the screen as tiles, beside and below each other; a new one comes last and the others make room.
The one with the bright frame has the keys. There are nine workspaces, on each screen when there are several, and the top bar has the numbers of those in use.

**Icons in the top bar** show which of the larger programs for Linux run: Steam and Discord always, Firefox while it goes on without a window. Closing the window of one of them only hides it. A click on the icon brings the window back, the right button gives
a menu with Open and Quit, and for Steam its pages (`steam show library`, `friends`, `store`, `downloads`, `settings`). The pictures are the programs' own, from their files on this PC; without them there are two letters. Signs of other programs (the "StatusNotifierItem" of Linux) are not shown yet. `linux_app` and `linux_icon` in `src/kernel/linux.c`, `program` in `src/live/menus.wren`.

| | |
|---|---|
| Start+H | all the keys |
| Start+Space | the search window: programs, places, settings, commands, sums, files and folders, or the web |
| Start+Enter | one more terminal, from wherever you are, in the folder of the last one (up to nine). Start+D goes back to one that is open |
| Start+B | Firefox (or sildenWEB) |
| Start+E | FILES: your files and folders |
| Start+Q | closes the window: ends the program, puts Firefox away. The last terminal stays |
| Start+D | to the terminals, from everywhere |
| Start+arrows, or a click | another window gets the keys; at the edge the one on the screen that stands there. The wheel turns the one under the pointer, whoever has them |
| Start+Shift+arrows | the window changes places with the one beside it. At the edge it goes over to the screen that stands there, to the near edge of it, and the next arrow takes it further |
| Start and the left mouse button | the same: the window gets smaller and floats at the pointer. Let it go over another one, also on the other screen, and it drops in there; the bright frame shows where |
| Start and the right mouse button | moves the nearest edge of the window: wider, narrower, higher, lower. What is in it follows all the time, also Firefox, Discord and the windows of Steam |
| Alt+Tab | all windows on all screens and workspaces, the one used last first, and a small map of each screen. Tab goes on, Shift+Tab back, letting go of Alt goes there, Esc stays. Also out of a game |
| Start+F | this window alone on the whole screen, and back. Meanwhile Start and the arrows left and right show the others one by one, and up and down lead to a screen that stands there |
| Ctrl+Shift+Esc, or Ctrl+Alt+Del | SILDSCOPE floats in the middle of the screen, also above a game; once more puts it away |
| Start+V | the window floats above the others, and back among them. Start and the left mouse button, or Start+Shift+arrows, move it; Start and the right button change its size |
| Start+1 to 9 | that workspace |
| Start+Shift+1 to 9 | sends the window to that workspace; you stay where you are |
| Start+Ctrl+Alt+arrows, or Ctrl+PgUp and Ctrl+PgDn | the next workspace or the one before, as three fingers to the side do: all that are in use, and an empty one. The other screens stay as they are |

A tile is at least 30 characters wide and 6 lines high. When there is no room for one more, it opens on another workspace, and the top bar says which. A program that is open already is
not opened twice: the keys go to it, wherever it is. `windows` lists what is on every workspace. The widths and heights hold until the number of windows changes, and come back after sleep like
everything else.

<a id="windows-of-programs"></a>**Firefox, Steam and Discord** can have several windows, and each is one of sildenOS' own. The first is called `WEB`, `STEAM` or `DISCORD`, the others `STEAM 2` and so on in `windows` and in the log; the frame shows what the window calls itself. A new one comes
beside the first one of its program, and gets the keys when that had them. Start+Q closes the one with the keys; when it is the last one, the program goes on out of sight. When the first one is closed, another takes its place. Up to six have a
place of their own, and further ones come on top in the first. What belongs to a window, such as a question or a menu, is drawn in that window. How: `wl.c` puts all windows of a program together to one picture, one below the other, and each
tile shows its part of it (`WlView` in `wl.h`, `linux.c`, `tiles_put` in `tiles.c`). Tests: `tests/vm/programwindows.py`, `tests/host/wl_fuzz.c`.

**Programs that you start in a terminal** can open windows too, if they speak Wayland (for X11: through `Xwayland`). All of them share one place: the first window is called `WINDOW`, the others `WINDOW 2` to `WINDOW 6`, and the frame shows what the window calls itself. A new one comes beside what is there and does not take the keys: click on it, or go there with the keys for windows. Start+Q asks the window to close; the program still belongs to its terminal, where Ctrl+C ends it.

LIVE STATS at the right are there while a program is alone. All of it is `src/kernel/tiles.c`; tests: `tests/vm/tiles.py`, `tests/vm/workspaces.py`, `tests/vm/desktop.py`. Other keys for them: `config`.

**Search** (`src/live/search.wren`): type parts of a name, in any order; words may also be in the path (`holiday list`). Arrow keys choose, Enter opens, Esc closes.
Programs and places come first, then `/home`, then `/src`. The list of files is made anew in the background each time the window opens. Text opens
in the editor, a folder in FILES, web pages, pictures, PDF, music and film in Firefox, and anything else shows its folder in FILES.

Every terminal has its own text, folder and line; the commands typed before (arrow up) are shared. A program for Linux (`claude`, `git`, `python3`, `lx ...`)
belongs to its terminal, up to nine at once: while it works or waits for an answer, the other terminals can be used. Ctrl+C ends the one in front, and closing a terminal ends its program. Commands of sildenOS itself run one at a time, and the other
terminals wait meanwhile; every other window can be used. Test: `tests/vm/terminals.py`. The top bar shows the network, processor, memory, the temperatures of the processor and of an NVIDIA card, battery and time, and for some seconds what sildenOS has to say. It is drawn by `/src/live/ui.wren`,
the text in the terminals by `src/kernel/term.c`.

### The trash

FILES shows what is in the selected file on the right: text, or the picture itself (PNG, JPEG, WebP, BMP, GIF, SVG). Enter opens a picture in sildenWEB. Tests: `tests/vm/preview.py`.

The right mouse button on a file, a folder or an empty place opens a menu with all that can be done there; a finger that rests, or M, does the same. Test: `tests/vm/filemenu.py`.

### USB drives, and the other drives in the PC

A USB drive or SD card that is plugged in is a folder in `/usb` about a second later, with the name of the drive (spaces become `-`). In FILES, U goes there. FAT32 and exFAT can be read and written; FAT32 holds
files up to 4 GB. NTFS can only be read. ext4 and encrypted drives (BitLocker, LUKS) are named in a message and left alone. The drive that sildenOS started from is not among them.

| Command | What it does |
|---|---|
| `drives` | the USB drives, their size and free space, and below them the drives inside this PC with a number each |
| `drives add 2.1` | makes a drive inside this PC a folder in `/drives`, now and after every start. 2 is the disk, numbered as in `disks` and in FILES, 1 the first thing on it |
| `drives remove <number>` | takes it away again. What is on it stays as it is |
| `eject [<name> \| all]` | writes everything down and lets go: then pull it out. Eject is in the menu of FILES too |

A drive that is pulled out without it loses at most the file that was being written. Should the PC's firmware hang on a drive, the next start leaves drives alone; `drives on` tries again.

**Inside the PC** nothing is opened until you add it. The partitions that Windows starts from, small ones, and the disk of sildenOS are not in the list. NTFS is only read, on purpose: Windows often does not let go of its drives when it shuts
down (fast startup), and writing to them then would do damage. FAT32 and exFAT are written to like USB drives; shut Windows down with `shutdown /s /t 0` before you do that. A drive is known by its number in the partition table,
kept in `/system/drives.cfg`. What NTFS cannot show: files that Windows encrypted, or packed with `compact /exe`, and links to other folders. Games on such a drive: see Steam.

Code: `src/kernel/drives.c`, `exfat.c`, `ntfs.c`. Tests: `tests/vm/drives.py`, and `tests/host/ntfs_test.sh`, which compares every file with what ntfs-3g reads and then tries damaged drives.

### Zip files

| Command | What it does |
|---|---|
| `zip <file or folder> ...` | packs into a zip file with that name; `zip <new.zip> <files> ...` chooses another |
| `unzip <file.zip> [folder]` | unpacks into a new folder with its name, or into that one |
| `unzip -l <file.zip>` | what is in it |
| `jobs`, `jobs stop` | what is going on in the background, and ends it |

Enter on a zip file in FILES unpacks it, Ctrl+Z takes that back. Nothing is ever replaced: a new file gets another name when its own is taken. Names in a zip file that lead out of the folder are kept inside it,
links are left out, and what does not match its checksum is not kept. Files up to 4 GB can be packed. Zip files with a password cannot be opened. Code: `src/kernel/zip.c`. Test: `tests/vm/zip.py`.

What you delete in `/home` or `/src`, with Del in FILES or with `rm`, goes to the trash and stays there for 30 days. In FILES, Ctrl+Z brings the last one back
and B shows the trash: Enter puts a file back where it was, Del deletes it for good, E empties the trash. `trash`, `trash back 2`, `trash back a.txt`,
`trash delete 2` and `trash empty` do the same. If the old name is taken, the file comes back as `name-2`. Shift+Del and `rm -f` delete for good, and
elsewhere on the disk there is no trash. What Firefox and Linux delete does not go through it either. The files are in `/system/trash`; they
take up space until they are gone. The code is in `src/kernel/trash.c`.

## Quick settings

**Start+A**, or the button with the three sliders in the top bar. Up and Down choose, Left and Right change, the mouse and a finger do both. What the PC does not
have is not shown. The rows are settings of SETTINGS: the class `Quick` in `src/live/settings.wren` says which.

The brightness works through the ACPI tables (`_BCM`), so only where the firmware offers it; `brightness` says whether it does. See `src/kernel/light.c`.

## Calendar and reminders

**Start+C**, or "Calendar and reminders" in the menu of the clock. Arrows choose a day, PgUp and PgDn a month, Home goes to today. N, Enter or a double click
writes a reminder for that day: `18:30 dinner`, or `9:00 every week meeting`. Without a time it is 9:00. D deletes the one that is chosen, Tab goes to the next.

In the terminal, `remind` lists what is coming, and `remind delete 2` deletes. A new one starts with when it is: `remind 18:30 dinner` (tomorrow, if it is later
than that already), `remind tomorrow 8:15 call home`, `remind friday 9:00 every week meeting`, `remind 24.12 every year presents`, `remind 2027-01-31 9:00 tax`,
`remind in 2 hours bread`. "every" can be day, week, month or year.

A reminder is a notification in the corner; what was due while the PC was off comes up after the start. The PC does not wake up for one. They are lines such as
`2026-12-27 09:00 every week text` in `/home/reminders.txt`, which you can edit. The code is in `src/live/calendar.wren`.

## Letters

Letters come from an outline font, JetBrains Mono (`assets/fonts`, on the disk in `/system/fonts`), and are drawn once for each size. `letters pixel` takes the pixel letters
(Terminus), which the boot manager and safe mode always use. `letters /home/documents/Name.ttf` takes a TrueType font of your own; its letters must all be equally wide. Lines, corners and
blocks are drawn by `src/kernel/letters.c`, so they meet at every size; what the font lacks comes from the pixel letters. `scanlines on` darkens every third to sixth row, like an old
screen; how much is in the theme. Both are also in SETTINGS and the config file (`letters`, `scan lines`). `soft_row()` in `src/kernel/screen.c` mixes four pixels at a time. Test: `tests/vm/usable.py`.

## Wallpaper

Behind the terminals, and much darker behind the other windows, is `sunset`, unless you choose something else. **Start+Shift+W** takes the next one: `highway`, `city`, `peaks`, `ocean`, `pyramid`,
`planet`, `tunnel`, `circuit`, `dunes`, `contours` and `stars`, which are all drawn in the colors of the theme, then the pictures (PNG, JPEG, WebP, BMP, GIF) in `/home/pictures/wallpapers`, then none. Also in SETTINGS, quick settings and `wallpaper <name | picture | next | off>`.
Pictures fill the screen and are darkened, or made pale with a light theme, so that the text stays readable. The code is in `src/kernel/wall.c`; `src/kernel/screen.c`
puts it where a cell of the terminals has the ordinary background. `tests/host/wall_test.c` draws them on another PC, to look at
them while designing. Test for this and the three before it: `tests/vm/daily.py`.

## Top bar and power button

Right-click, click or tap on a part of the top bar for its menu: the network (Wi-Fi on and off, the networks heard at the last search, details, firewall),
processor and memory, heat, battery, the clock, and the rest of the bar (new terminal, search, settings). A dot marks what is in force now. The arrow keys
and Enter work in a menu too; Esc or a click beside it closes it.

The power symbol at the right end, or **Start+P**, opens a window in the middle: LOCK, SLEEP, RESTART and POWER OFF, and LOOK FOR KEYBOARDS, with the arrow keys and Enter, their
first letters (L, S, R, P, K) or a click. With unsaved changes in the editor, restarting and switching off ask once more; sleep keeps them.

The menus are in `src/live/menus.wren`. `ui.wren` says where the parts of the bar are, with `Screen.hotspot(x, y, w, h, "network")`. Test: `tests/vm/topbar.py`.

## Notifications

A message lies in the upper right corner for some seconds (warnings longer), over anything. A click opens what it is about, the cross closes it. The last 30
are in the list of `notify`, the newest six also in the menu of the clock; an orange dot beside the clock says that there is something new. They are kept until
the PC is switched off, and none is shown while the PC is locked. `notify off` keeps them out of the corner, except warnings; `notify <text>` sends one.

Downloads: Firefox calls a file `something.part` until it is complete, and `src/kernel/share.c` sees the new name. Nothing comes up while Firefox is in front,
since it says so itself. The network counts as gone after 15 seconds. In C: `notify(C_OK, "sildscope", "Title", "text %d", n)`, where the second one is what a click
does (a command, `open:/home/file`, or nothing); in Wren: `Sys.notify("Title", "text")`. The code is in `src/kernel/notify.c`, the test is `tests/vm/notify.py`.

## Pictures of the screen

Print Screen or **Start+S** saves the whole screen, **Start+Shift+S** or Shift+Print Screen a part: draw a frame with the pointer (Enter takes everything, Esc
stops). They are PNG files in `/home/pictures`, without the pointer in them; Firefox finds them in the shared folder. `screenshot`, `screenshot area` and
`screenshot <file.png>` do the same. The picture is also on the clipboard: Ctrl+V puts it into a page in Firefox.

**Start+Shift+D** (or `draw`) lets you draw on the screen first. The picture stands still meanwhile. The tools are in the bottom row, which is not in the screenshot:

| Key | |
|---|---|
| P L A B M | pen, line, arrow, box, marker |
| 1 to 8, + and - | color, thickness |
| Ctrl+Z, Backspace or the right button | takes the last one back; Delete takes all of them |
| Start+Shift+S | a frame around a part, with the drawings; Esc goes back to drawing |
| Start+S, Print Screen or Enter | the whole screen with the drawings |
| Esc or Start+Shift+D | puts the drawings away |

A finger draws from the moment it lands. After the screenshot the drawings are gone.
The code is in `src/kernel/shot.c`, the tests are `tests/vm/screenshot.py` and `tests/vm/draw.py`.

## Sound

sildenOS has its own driver for HD Audio, the kind of sound controller that nearly every PC has. Headphones that are plugged in make the speakers quiet.

| | |
|---|---|
| `play <file>` | plays an MP3 or WAV file, also with Enter in FILES. `play` says how far it is, `play pause` stops it for a while and goes on, `play stop` ends it |
| `volume 60`, `volume +10` | how loud, 0 to 100. Also the keys on the laptop, quick settings (Start+A, or VOL in the top bar) and SETTINGS |
| `volume mute`, `volume on` | nothing is heard at all, and back |
| `sound` | which chip there is, what is connected to it, and how often something went wrong |
| `sound test` | a tone on every connector, left and then right. `sound test 21` only on connector 21 |
| `sound facts` | how the sound chip is set up. Plays and changes nothing |
| `sound on`, `sound off` | switches chips by Realtek off, also after a restart. `sound on` then tries them out first, a quarter of a second at a time |
| `sound test chip` | a tone from the sound chip alone, which nothing else touches for three seconds. If this is harsh too, the reason is the chip's settings or the amplifier |
| `sound output` | where the sound can go, and where it goes now |
| `sound output 2`, `sound output speakers` | it goes there from now on, also in the middle of a song and after a restart |
| `sound output auto` | sildenOS chooses, as it comes: headphones that are plugged in or connected, otherwise the speakers |
| `sound jingle on` | four seconds of the eighties at every start (`src/kernel/jingle.c`); `sound jingle` plays them once, `off` is how it comes |
| `sound blips off` | notifications make no tone |

**Where it comes out** is also in quick settings (Start+A, "Comes out of"), in SETTINGS under Sound, and in the window DEVICES. With a way out that you chose, nothing changes when something is plugged in. Headphones over Bluetooth get the
sound when they connect, whatever was chosen; choosing another one sends it there, and they stay connected. HDMI and DisplayPort are listed, but sildenOS cannot play over them yet. The choice is
`output=` in `/system/sound.cfg`. Tests: `tests/vm/output.py`, with two sound chips; with `-DAUDIO_PAIR` in `src/build.lst` and the argument `pair` one chip pretends to have speakers and a socket.

**Microphones.** A microphone runs only while something listens, and then **MIC** stands in the top bar: red while it hears you, yellow when something wants to listen but there is no microphone (then it gets silence). Firefox still
asks for each page whether it may listen.

| | |
|---|---|
| `sound input` | which microphones there are, and which one is used when something listens |
| `sound input 2`, `sound input auto` | that one from now on; `auto` takes what is plugged in, otherwise the one in the PC |
| `sound input level 70` | how loud, 0 to 100; 50 leaves it as it comes, 100 is four times as loud |
| `record /home/test.wav 5` | records five seconds and says how loud it was; `play /home/test.wav` plays them. Escape ends it earlier |

Each has a switch in the window DEVICES: one that is off is never opened. It works with microphones on the sound chip: a socket, or one in the PC that hangs on that chip. It also works with
microphones on USB, and boxes with a socket for one, that speak version 1 of the standard for sound on USB (`src/kernel/usbmic.c`), also behind a hub, and `auto` takes them first. It does not yet work with those that only speak version 2, with the ones in many newer AMD
laptops, which have a way of their own, and with a microphone on another sound chip than the one that plays. Programs read `/dev/mic` through PulseAudio (`src/kernel/lx.c`), and `/dev/mic1` to `/dev/mic6` are the microphones one by one: one listens at a time, and the last program to begin with one of them decides which (`mic_names` in `src/kernel/mic.c`; `tests/host/micname_test.sh`). Steam does not hear anything yet. `log mic` says what happened. The files are
`src/kernel/mic.c` and `rec_open` in `src/kernel/audio.c`; tests: `tests/host/usbmic_test.sh` and `tests/host/ears_test.sh` for USB, `tests/vm/mic.py`, which gives the emulator's sound chip a tone to hear, and `tests/vm/micpulse.py`, in which a program for Linux records it.

Firefox is heard too, with the same volume: PulseAudio mixes what it plays and writes it to `/dev/sound` (`src/kernel/lx.c`). In the virtual machine Linux sees a sound card that is
made up by `src/kernel/vmdev.c`; without a sound chip that sildenOS knows there is no such card. Some laptops have an amplifier for the speakers that needs a driver of its own; then the headphones work and the speakers stay
quiet. `hardware` says whether the ACPI tables name one. The driver is `src/kernel/audio.c`, `src/kernel/sound.c` is the look at the chip for `hardware`, and MP3
files are read by minimp3. Test: `tests/vm/sound.py`, which listens to what the emulator's sound chip gets, and `tests/vm/ffsound.py` for the sound from Linux. `tests/vm/tone.py` looks
for damage in a plain tone; with `-DAUDIO_ODD` in `src/build.lst` the chip says wrong things about where it is, as some do. `tests/vm/ffvideo.py`: the real Firefox with a video.

If Linux "crashed so badly" in the emulator, that is QEMU (seen in 11.1.2): it gives Linux an interrupt twice. In `target/i386/tcg/system/svm_helper.c`,
`helper_vmrun`, add `cs->exception_index = -1;` after `do_interrupt_x86_hardirq(env, vector, 1);`. Real processors do not have this.
QEMU also gives all cores one clock, which laptops may not. To pretend otherwise, take `skew * env_cpu(env)->cpu_index` off what `cpu_get_tsc` in `hw/i386/x86-cpu.c` returns:
with a skew of 200000 the video in `tests/vm/ffvideo.py` ran at half speed up to 1.43.

## Devices
`devices` lists everything in and on this PC, sorted: sound out and in, Bluetooth, network, keyboard and mouse, screens, camera, drives, and what else is on USB, each with how it is. `devices window` opens the same as a window (also "devices" in
the search, and SETTINGS under Sound).

| | |
|---|---|
| `devices off 4`, `devices on 4` | the switch of number 4, also after a restart |
| `devices use 2` | the sound goes there |
| `devices window` | Up and Down choose, Enter or a click on ON does it, Space for sound (there Enter means: the sound goes here), A leaves the sound to sildenOS |

- **What has a switch**: ways out for sound, the Bluetooth chip and everything that is paired, Wi-Fi, the network cable, keyboards, mice, the touchpad, touch on the screen, each of two screens, and the other drives (off: no longer in `/drives`; a USB
  drive is ejected). Nothing on a drive is changed. Paired headphones that are switched off are let go, turned away and not called.
- **What has none**: the disk of sildenOS, the only screen, and what nothing uses anyway: cameras, HDMI sound. The microphone of Bluetooth headphones has a switch, which is off at first, see Bluetooth.
- It asks first when it is the only keyboard, or when the test link runs over that network. When the other keyboard goes away, one that was switched off works again until there is another, unless you had said yes to that question. The receiver of a mouse, which often says that it is a keyboard too, only counts as another one when somebody has typed on it.
- Two USB keyboards of the same model count as one, also two mice.
- **Safe mode and the installer take no notice** of what was switched off: press S at the splash screen, then everything is on. The list is `/system/devices.cfg`; deleting it switches all of that on again.
- Files: `src/kernel/devices.c`, `src/live/devices.wren`. Test: `tests/vm/devices.py`, and for headphones `tests/vm/bluetooth.py wheel`.

## Settings

The SYSTEM tab has two pages: OVERVIEW and SETTINGS. Enter or Tab goes to SETTINGS, Esc goes back; `settings` in a terminal opens it from anywhere,
`settings mouse` (or `appearance`, `screens`, `keyboard`, `power`, `network`, `browser`, `lock`, `start`) at that group, and Start+Space finds each of them by its name.
Up and Down choose, Left and Right change, Tab goes to the next group, and Enter does things such as opening the password form. With the mouse: click a
setting, then the arrows beside its value. Changes work at once and are saved; the firewall is the exception, it is on again after a restart.

Every setting is changed with the command the terminal has for it (`mouse speed 12`, `fan max`), so both always agree. Those commands can do a little
more, such as `net dns` and `firewall allow`. Another setting is one line in `Settings.all` in `src/config/settings.wren` (and its name for the config file in `Settings.keys`); what it is now comes from `setting_get()` in `src/kernel/settings.c`.
Test: `tests/vm/settings.py`.

## Keys

Start+Space searches: programs, files, settings, commands, a sum, or the web. Start+H shows all the keys. Start+A opens quick settings, Start+C the calendar, Start+K Bluetooth, Start+Shift+W changes the wallpaper. Start+S takes a picture of the screen, Start+Shift+D draws on it first. F1-F7 open a part of the system, Start+Ctrl+Alt+arrows (also Ctrl+PgUp/PgDn) go through the workspaces, F12 next theme, Ctrl with + - 0 changes the text size, PgUp/PgDn scroll, Tab completes (commands, what can follow them, names, files; several possibilities are listed), Ctrl+C stops a program.
Norwegian layout is the default (`keymap us` for US). **Apple's keyboards** with Norwegian keys have `keymap no-mac` (also in SETTINGS, Keyboard, and when installing): what is printed on them is what they write, and what Option gives on a Mac too: Option+7 `|`, Option+8 and 9 `[` `]`, with Shift as well `\` `{` `}`, Option+4 `€`. Both Option keys do that, so what Alt does elsewhere does not exist with this layout, such as Alt+Left in Firefox (Ctrl+[ goes back); Command is Start. Firefox, Discord and Steam take a new layout from their next start on. It is made from Unicode's description of Apple's layout; `tests/vm/keymac.py`.
A laptop's built-in keyboard is read by sildenOS itself, so
every key works, including `<` `>` `|` next to left Shift. `keyboard` shows the driver; `keyboard firmware` goes back
to the PC's own driver (US keys only), `keyboard own` returns. Safe mode and a start that stopped while switching use
the firmware's driver.

Keyboards and mice on USB are read by `src/kernel/usbhid.c`, at any port, behind a hub or a dock, and plugged in at any time; it takes about a
second to notice them. `keyboard` lists them. `keyboard usb firmware` leaves them to the PC's own driver (US keys only, and not every PC has one for
mice), `keyboard usb own` takes them back. A PC
that starts fast may leave its USB ports asleep; they are woken behind the splash screen, and left alone after a start that stopped there. The installer and safe mode always use the firmware's: there the key next to Z types `'` and `*`, so use
AltGr+, and AltGr+. for `<` and `>`. Keys for the volume on a USB keyboard, and tablets, do not work yet. Test: `tests/vm/usb.py`.

**A keyboard that is plugged in and stays dead.** The firmware looks at a port once when something changes there. A keyboard that is not ready with its first answers by then, or a plug that makes bad contact for a moment, is forgotten, and only pulling it
out helps. So sildenOS watches the ports itself (`src/kernel/usbport.c`): when nothing new has shown up four seconds after something was plugged in, the port is reset, up to eight times in three and a half minutes, by the
firmware first and then without it. At the third time the whole controller is started anew instead, but only when no keyboard types and nothing but keyboards, unused receivers and hubs hang there. A port of a hub is reset too while there is no
keyboard. A drive, a network adapter, Bluetooth and whatever works is never touched, nor anything at super speed (USB 3). Something at high speed that the firmware shows nothing of could be a slow drive or a keyboard: it is given 15 seconds, and reset only while no
keyboard works. What the firmware does show, but what does not start in sildenOS, is tried again after 2, 4, 8 and more seconds, and reset in between.

- **Quick taps get lost while a game runs, or the mouse is not smooth:** `keyboard usb fast on`. Then sildenOS lets the USB controller fetch the reports of keyboards and mice by itself. A device goes over while it is used and nothing is held down. When it is not heard within ten seconds it goes back to the firmware, and after three times it stays there. `keyboard usb fast` says how many go this way, `keyboard usb fast off` ends it. If the PC stops before anything was heard that way, the next start leaves it out.
- **With the mouse alone:** click on ⏻ at the right end of the top bar, then on LOOK FOR KEYBOARDS (the same as `keyboard usb again`). It takes up everything anew on which nobody has typed; mice may stand still for a second or two. RESTART and POWER OFF are there too. On the
  lock screen the same is offered to click on when no keyboard answers. The search, SETTINGS and the tabs can be clicked as well, but there is no keyboard on the screen yet.
- **What happened:** `log usb` has a line for everything that is plugged in or out, what the firmware showed of it, with its parts, and each step that was tried. After a restart: `log last usb`. `keyboard` shows what is being tried just now.
- Lines worth looking for: `the firmware has shown nothing new` (it does not see the keyboard, and the port is reset), `the firmware keeps it`, `cannot be listened to` or `description cannot be read` (it sees it, sildenOS gets no keys from it),
  and no line at all after plugging it in (the controller itself saw nothing: the plug, the cable or the port).
- Keyboards that have no simple report, only one of their own, work too, also with keys and a mouse in one part.
- Test: `tests/vm/kbdswap.py` (needs a QEMU with usb-redir).

Receivers of mice and game controllers are often a keyboard too, and some send their reports in a way of their own although the simple one was asked for: the device's description says how to read them. A Shift, Ctrl, Alt or
Start key that one device holds for 20 seconds no longer counts once you type on another; `log usb` says which device it was, and `keyboard` which one holds such a key now. If typing goes wrong, press and let go Shift, Ctrl, Alt,
AltGr and Start once each. Test: `tests/vm/keypad.py` (needs a QEMU with usb-redir).

## Making a release

1. Write what is new in `CHANGES.md` (a new first part, `## 1.19`) and put the same number in `src/kernel/kernel.h` and `src/boot/loader.c`.
2. Commit and push. Then on GitHub: Actions, *release*, **Run workflow** (or a tag like `v1.19`).

GitHub does the rest (`.github/workflows/release.yml`): it builds the ISO, starts and installs it in a virtual PC, publishes it with the files for `update`
(`tools/release.py`), and lets the virtual PC look for updates there. The Linux image is made anew only when `linux/base.sh` or `linux/system` has changed, the tools when `linux/tools.sh` or that image has, Steam's when `linux/steam.sh` or `linux/steam` has
(`tools/linux-image.sh`); otherwise the one of the last release is used, so that nobody has to fetch it again.

## How it is built

- `src/boot/loader.c`: boot manager. `src/kernel/`: the kernel. `src/lib/`: small C library. `src/live/`: live files.
  `src/vendor/`: what comes from others (TinyCC, BearSSL, Wren, LAI, QuickJS-ng, MicroPython, Lua).
- `src/kernel/silden.h`: the interface for your own programs. `src/kernel/exports.c`: the functions they may call.
- `src/build.lst`: the file list used both by `build.sh` and by `build`; both give a byte-identical kernel.
- The kernel stays in UEFI boot services and uses the firmware's drivers for keyboard, disks and screen. That is what
  makes it work on ordinary PCs. The price: one program on the screen at a time (its helpers run beside it, `src/kernel/smp.c`), no memory protection between programs.
  The Wi-Fi driver (`src/kernel/wifi.c`) is ported from Linux mt76.

Tests: `tests/vm/web.py` (the browser), `tests/vm/js.py` (JavaScript; `tests/data/js/*.txt` are Chrome's answers), `tests/vm/linux.py`, `tests/vm/e2e.py`, `tests/vm/extra.py`, `tests/vm/net.py` (needs root and openssl), `tests/vm/firewall.py` (needs root), `tests/vm/new11.py`, `tests/vm/sleep.py`, `tests/vm/kbd.py`, `tests/vm/mouse.py`, `tests/vm/hang.py`, `tests/vm/battery.py`, `tests/vm/fan.py`, `tests/vm/cores.py`, `tests/vm/lag.py`, `tests/vm/zoom.py`, `tests/vm/selecting.py`, `tests/vm/touch.py`, `tests/vm/takeover.py`. They reset the virtual machine.
**A fast PC for the tests**: `tools/testpc.sh setup` makes one of any Linux with KVM, also of Ubuntu inside Windows (WSL 2, started as root). It installs the packages, fetches the source and
builds it; `tools/testpc.sh go main a:smoke,tiles b:lx` then builds the newest source and runs tests side by side, each letter in a copy of its own. Without words after it, it says what else it does.

Without the emulator: `tests/host/web_fuzz.py` (damaged pages for the page engine), `tests/host/js_fuzz.sh` (random changes by scripts), `tests/host/brotli_test.py`, `tests/host/touchpad_test.sh`, `tests/host/tls13_test.sh` (against OpenSSL's and, if installed, GnuTLS's
servers), `tests/host/inflate_test.py`, `tests/host/cookie_test.c`, `tests/host/pointer_test.c`, `tests/host/gesture_test.c`, `tests/host/synaptics_test.c`, `tests/host/wifi_test.sh`, `tests/host/wpa_test.sh`, `tests/host/wpa_handshake.py`, `tests/host/mt7921_layout.c`.

## Licences

Included: NVIDIA's open kernel modules 620.73.04 (MIT and GPL 2, built unchanged by `tools/nvidia-driver.sh`, which also says where the source is; licence: `linux/gpu/COPYING`, and beside the driver on the disk), xwayland-satellite (MPL 2.0, unchanged, in `games.img`; `linux/games.sh` says which version and where its source is), the Linux kernel (GPL 2, `linux/README` says where its source is), QuickJS-ng (MIT, `src/vendor/js/LICENSE`), MicroPython (MIT, `src/vendor/micropython/LICENSE`; in it re1.5, BSD-3-Clause, `lib/re1.5/LICENSE`, and Brad Conte's SHA-256, public domain), Lua (MIT, `src/vendor/lua/LICENSE`) and the maths functions of openlibm (MIT, BSD and ISC, `src/vendor/js/libm/LICENSE.md`), JetBrains Mono (SIL OFL, `assets/fonts/LICENSE-JetBrainsMono.txt`), the Liberation fonts (SIL OFL) and DejaVu Sans (Bitstream Vera licence) in `assets/fonts/`, stb_image and stb_truetype (public domain), minimp3 (CC0), nanosvg (zlib licence), simplewebp (BSD-3-Clause) in `src/web/lib`, Brotli's word list (MIT, `assets/fonts/LICENSE-brotli.txt`), TinyCC (LGPL 2.1, `src/vendor/tcc/COPYING`), BearSSL (MIT, `src/vendor/bearssl/LICENSE.txt`), Mozilla root certificates (MPL 2.0) Terminus Font (SIL OFL, `src/font/LICENSE-Terminus.txt`), Wren 0.4 (MIT, `src/vendor/wren/LICENSE.txt`), LAI (MIT, `src/vendor/lai/LICENSE.txt`), code ported from Linux mt76
(BSD-3-Clause-Clear, MediaTek Inc.), loading the Bluetooth chip's program follows btmtk (ISC, MediaTek Inc.) and the MediaTek MT7961 and MT7902 firmware for Wi-Fi and Bluetooth (`assets/firmware/mediatek/LICENSE-mediatek.txt`).
