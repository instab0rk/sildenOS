# sildenOS

> [!CAUTION]
> **Experimental, and entirely at your own risk. Not for production, nor for a PC or data that you depend on.** sildenOS controls the hardware directly: it can lose your
> data and could damage the PC. **Installing erases the whole disk you choose.**

**A Unix-like operating system for ordinary PCs that is yours to change, all of it.** It has a kernel of its own, written from scratch, and runs programs made for Linux. It looks like a terminal from the eighties on a sharp screen, runs directly on the hardware, and carries its
own source code, editor and compiler. Save a file and the change is on the screen. Break something and you go back to the snapshot before.

![Every window is a tile](docs/pictures/desktop.png)

## Make it your own

The goal is an OS without a part that you cannot change. Do whatever you want with it:

- **Looks and keys**: themes, wallpapers, letters (any monospaced TrueType font, or pixels) and every shortcut, in SETTINGS or one [config file](docs/MANUAL.md#the-config-file).
- **The interface**: windows, menus and commands are small files in `/src/live`, changed while they run.
- **The kernel**: drivers and all. It compiles itself, on the PC that it runs on.
- **Your own programs**, written in its editor and started with Ctrl+R:

| Language | |
|---|---|
| **Python** | MicroPython 1.26 |
| **JavaScript** | QuickJS-ng, ES2023 |
| **Lua** | 5.5 |
| **C** | TinyCC, the compiler that builds the kernel |
| **[Wren](https://wren.io)** | what the interface is written in; these programs get a window |

| The system's own source, in its own editor | NETWORK_TOOL: what is on your network |
|---|---|
| ![The editor](docs/pictures/editor.png) | ![NETWORK_TOOL](docs/pictures/network_tool.png) |
| **One search for all of it: Start+Space** | **Everything that can be set, in one place** |
| ![The search](docs/pictures/search.png) | ![Settings](docs/pictures/settings.png) |

<sub>The network in the picture is made up. What NETWORK_TOOL finds stays on your PC, encrypted.</sub>

![Firefox beside a terminal that runs a Linux program](docs/pictures/firefox.png)

## What is in it

- **A desktop from the keyboard**: every window is a tile, nine workspaces, a calendar, and one search for programs, files, settings, commands, sums and the web.
- **Drivers of its own**: Wi-Fi, Bluetooth, fingerprint reader, sound, touchpad, touchscreen, external screens. A firewall that is always on.
- **DEVICES**: everything in and on the PC in one list, with a switch for each, and a choice of where the sound comes out and which microphone listens.
- **Tested from afar**: `testlink on` lets another PC on your network type, look at the screen and install builds on a test machine. Off by default, encrypted, and only with a code.
- **USB drives and zip files**, FAT32 and exFAT, and NTFS to read. The other drives in the PC can be added: `drives`.
- **Firefox**, the genuine one, as a program among the others: no Linux underneath and no virtual PC to start. With sound, and shut in a space of its own.
- **Discord**, its own program for Linux, in a tab beside Firefox and run in the same way: `discord`. New, and not tried with a real sign-in or a call yet.
- **Steam**, directly on sildenOS as Firefox and Discord run: `steam`. Each of its windows, and each one of Firefox, is a window of sildenOS. New: tried up to its window for signing in, and with small Windows programs through Wine; no game yet. The processor does the drawing so far. Also on Intel processors. The older one in a virtual PC is still there as `steam old`, but is not developed any further.
- **Programs made for Linux**, run the same way, so far in the terminal: `lx` opens a shell, `claude` is Claude Code in the terminal, with pictures in the chat and an add-on that comes along, and `claude connect` lets you use the PC from claude.ai/code, now and after every start, and read there what went wrong on it.
- **Tools for programmers**: `tools install` fetches git, gcc, make and Python. sildenOS can be built on sildenOS.
- **STDfs**, the Silden Technology Drive file system, made for M.2 drives. Your files are on it: a power cut never leaves half a file, and damage is noticed. *It is new: keep copies.* When a firmware refuses to use part of the PC's memory for a disk (as it seems, on a PC with 32 GB), sildenOS goes another way. The part the PC starts from stays on FAT32, because firmware reads nothing else.
- **Swap space**, if you want it: `swap auto` lets Firefox, Steam and other programs for Linux use the disk when memory gets short, encrypted. It takes only as much room as is needed at the moment, and gives it back.

## Which PCs

Any 64-bit PC with UEFI may start it. These are the ones it is made for:

| | How far |
|---|---|
| **Lenovo Yoga 6 13ABR8** (Ryzen 5 7530U) | Where it is made: Wi-Fi, Bluetooth, fingerprint reader, touch, sound, folding, screens over USB-C |
| **Lenovo ThinkPad T14 Gen 1** (AMD) | Starts and mostly works: touchpad, TrackPoint, fan. No driver for its Wi-Fi card: use a cable or a phone over USB |

| Motherboard | How far |
|---|---|
| **Gigabyte B650E EAGLE WIFI6E** (Ryzen 7 9800X3D, GeForce RTX 5080) | Starts, and Firefox works on it. The graphics card shows the desktop on its own connectors (5120x1440 at 240 Hz). Wi-Fi, Bluetooth, temperatures, fans and two monitors are written for it and still being tried |

Wi-Fi works with MediaTek MT7921 (also sold as AMD RZ608), up to Wi-Fi 6 on 80 MHz, and, untested, MT7902.

## Try it

1. Get the ISO from [Releases](https://github.com/instab0rk/sildenOS/releases/latest) and write it to a USB stick: `sudo ./write-usb.sh /dev/sdX`
2. Switch Secure Boot off, start from the stick. Its menu installs, upgrades and repairs.
3. After that, `update` gets the new versions.

![The installer](docs/pictures/installer.png)

Start+Space searches, Start+Enter opens a terminal, Start+B Firefox, and Start+H shows all the keys.

## Build it

    tools/deps.sh && tools/linux-image.sh && ./build.sh && ./run.sh      # Arch Linux; runs in QEMU
    tools/nvidia-driver.sh                                                # before build.sh, only for a PC with an RTX 5080: NVIDIA's open driver

[Manual](docs/MANUAL.md) · [What is new](CHANGES.md) · [Licences of what is included](docs/MANUAL.md#licences)
