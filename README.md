# SildenOS

A small operating system for ordinary PCs that you can change while it runs. The interface, the commands, the themes, the network and even the
kernel are source code on the disk of the PC itself, with an editor and a compiler beside them. Save a file under `/src/live` and the change is on
the screen at once; change the kernel and it rebuilds itself. Every step can be kept as a **snapshot**: if something breaks, you go back, and a version
that does not start is left by itself for the one before.

It runs directly on the hardware (64-bit, UEFI), looks like a terminal, and has Wi-Fi, tabs, touchpad and touch screen, programs written in
[Wren](https://wren.io), and Firefox in a small Linux of its own.

> [!CAUTION]
> **SildenOS is experimental. It controls hardware directly: processor speed, fan, embedded controller, touchpad, Wi-Fi and disks. It can lose your data
> and could damage the hardware it runs on. There is no warranty of any kind. Use it entirely at your own risk.**
>
> **`install` erases the whole disk you choose, with every system and file on it.** Do not use it on a PC you depend on, and keep backups.

It is made on and for a Lenovo Yoga 6 13ABR8 (Ryzen 5 7530U). Other PCs may work less well, or not at all; support for the ThinkPad T14 Gen 1 (AMD) has begun. Firefox needs an AMD processor with virtualization.

## Install

1. Get the newest ISO from [Releases](https://github.com/instab0rk/sildenOS/releases/latest).
2. Write it to a USB stick: `sudo tools/write-usb.sh /dev/sdX` (this erases the stick), or put it on a Ventoy stick.
3. Switch Secure Boot off, start from the stick, and look around; nothing is changed yet.
4. Type `install`, pick a disk, and confirm with `ERASE <number>`.

Later versions come with `update`.

## Use

| | |
|---|---|
| `help` | all commands |
| Start+Space | search: programs, files and folders |
| Start+Enter, Start+Q | one more terminal, close it; Start+arrows go from one to the next |
| Start+P | lock, sleep, restart or power off (also the button at the top right) |
| `play song.mp3`, the volume keys | music, and how loud; `sound test` tries the speakers |
| Start+A, Start+C | quick settings, the calendar with your reminders (also in the top bar) |
| Start+Shift+W | the next wallpaper |
| Start+S, Start+Shift+S | a picture of the screen, or of a part of it, in /home/pictures (also Print Screen) |
| Start+B, Start+D | Firefox, back to the terminals |
| Start+Shift+arrows | from one workspace to the next: terminals, Firefox, then what you opened |
| F1 to F12 | F1, F2 ... terminals, files, editor and so on, F12 changes the theme |
| Ctrl+S in the editor (F3) | saves; files in `/src/live` are applied at once |
| Ctrl+F, Ctrl+H, Ctrl+B there | find, replace, two or three files side by side |
| `build [note]` | keeps your changes as the next snapshot, and rebuilds the kernel if needed |
| `snap`, `rollback <name>` | list the snapshots, go back to one |
| `update` | is there a new version? Installs it as a snapshot if you say yes |
| `trash`, `trash back` | what was deleted, and bring it back |
| `remind 18:30 dinner` | a reminder |
| `wifi`, `net` | connect, and what is connected |
| `power`, `temp`, `fan` | speed, heat and cooling: `power quiet`, `power auto`, `power full` |
| `programs` | what is in `/home/programs`; `programs new <name>` starts one of your own |
| `matrix`, `clock`, `plasma`, `hello` | the small built-in programs, in `/home/programs/built-in` |
| `log`, `browser report` | what happened, when something goes wrong |

`S` while the first screen is shown starts in safe mode: without live files and settings.

## Build it yourself

    tools/deps.sh                    # packages (Arch Linux)
    tools/linux-image.sh             # the Linux for Firefox; leave it out for a system without Firefox
    ./build.sh                       # build/sildenos.iso
    ./run.sh                         # try it in QEMU

| Folder | What is in it |
|---|---|
| `src` | the system itself, which is `/src` on the PC: `kernel`, `boot`, `lib`, `web` (the page engine), `live` (the interface, changed while it runs), `config`; `vendor` is what comes from others |
| `programs` | the programs, `/home/programs` on the PC: a folder for each, and `built-in` for the small ones (`matrix`, `clock`, `plasma`, `hello`) |
| `assets` | fonts and Wi-Fi firmware |
| `linux` | the small Linux behind Firefox |
| `tests` | `host` runs on your computer, `vm` in a virtual PC; `data` is used by both |
| `tools` | packages, USB stick, releases |
| `docs` | the manual |

**More:** the [manual](docs/MANUAL.md) explains everything in detail, [CHANGES.md](CHANGES.md) says what is new.

## Licences of what is included

Linux (GPL 2, see `linux/README`), TinyCC (LGPL 2.1), BearSSL, Wren, LAI, QuickJS-ng (MIT), openlibm (MIT, BSD, ISC), Terminus and Liberation fonts (SIL OFL),
DejaVu Sans, Mozilla's root certificates (MPL 2.0), code from Linux mt76 and the MediaTek MT7961 firmware, and others. The full list is at the end of the
[manual](docs/MANUAL.md), the texts are beside the code.
