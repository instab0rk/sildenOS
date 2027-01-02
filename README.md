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

## Themes

Seventeen come with it. F12 takes the next one, SETTINGS lists them all, and a theme of your own is a few lines in [themes.wren](src/config/themes.wren).

| | |
|---|---|
| ![The theme synthwave](docs/pictures/themes/synthwave.png) | ![The theme aurora](docs/pictures/themes/aurora.png) |
| **synthwave** | **aurora** |
| ![The theme amber](docs/pictures/themes/amber.png) | ![The theme green](docs/pictures/themes/green.png) |
| **amber** | **green** |
| ![The theme miami](docs/pictures/themes/miami.png) | ![The theme neon](docs/pictures/themes/neon.png) |
| **miami** | **neon** |
| ![The theme blue](docs/pictures/themes/blue.png) | ![The theme noir](docs/pictures/themes/noir.png) |
| **blue** | **noir** |

## What you get

**The desktop**

- Windows arrange themselves side by side and fill the screen. Move between them with the Start key and the arrows, or with the mouse.
- Each screen has nine workspaces of its own.
- Start+Space finds your programs, files and settings. It also does sums and searches the web.
- Everything can be set in one place, from themes to power, and every shortcut can be changed.

**Programs you know**

- **Firefox** is the real one, with sound and video.
- **Steam** runs directly on sildenOS, and Windows games start through Proton. This is new: some games run well, others not yet.
- **Discord** has voice calls, and lets you pick a microphone by its name. Showing a screen in a call is new and hardly tried.
- **Claude Code** runs in the terminal, and can work on sildenOS itself.
- Many other programs made for Linux run too. `tools install` adds git, gcc, make and Python.

**Your hardware**

- sildenOS has drivers of its own for Wi-Fi, Bluetooth, sound, touchpads, touchscreens, fingerprint readers, USB microphones and several monitors.
- DEVICES lists everything in the PC, with a switch for each part.
- LIGHTS and the command `led` colour the case on Gigabyte boards, and a GMMK Pro keyboard with QMK firmware. They can follow your theme, and go off while the PC is locked.
- A network cable and Wi-Fi can be used at the same time.
- On a GeForce RTX 5080 the graphics card draws games.

**Your files**

- They are kept on STDfs, a file system made for sildenOS. A power cut does not leave half a file behind, and damage is noticed. *It is new, so keep copies.*
- USB drives and zip files open as you would expect. Windows drives can be added, and are only read.

**Your safety**

- A firewall is always on, and nobody can connect to the PC from outside.
- A program only sees a screen of yours after you have picked it, and SHARING is shown for as long as it does.
- Every change to the system is a snapshot, and you can go back to the one before.

## Which PCs

Any 64-bit PC with UEFI may start it. These are the ones it is made for:

| | How far |
|---|---|
| **Lenovo Yoga 6 13ABR8** (Ryzen 5 7530U) | Where it is made: Wi-Fi, Bluetooth, fingerprint reader, touch, sound, folding, screens over USB-C |
| **Lenovo ThinkPad T14 Gen 1** (AMD) | Starts and mostly works: touchpad, TrackPoint, fan. No driver for its Wi-Fi card: use a cable or a phone over USB |

| Motherboard | How far |
|---|---|
| **Gigabyte B650E EAGLE WIFI6E** (Ryzen 7 9800X3D, GeForce RTX 5080) | Used every day: Wi-Fi, Bluetooth headphones, a USB microphone, two monitors of different sizes (5120x1440 at 240 Hz and 1920x1080), and games in Steam on the graphics card |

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
