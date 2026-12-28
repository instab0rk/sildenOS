# sildenOS

**An operating system for ordinary PCs that you can rewrite while it runs.** It looks like a terminal from the eighties, runs directly on the hardware, and carries
its own source code, editor and compiler. Save a file and the change is on the screen. Break something and you go back to the snapshot before.

![Every window is a tile](docs/pictures/desktop.png)

- **Changed while it runs**: the interface, the commands, the themes, even the kernel.
- **A desktop from the keyboard**: every window is a tile, nine workspaces, search, a calendar, wallpapers.
- **Wi-Fi, sound, touchpad, firewall**: drivers of its own.
- **Firefox**, in a small Linux behind the glass.
- **Programs in Python, JavaScript, Lua, C or [Wren](https://wren.io)**: write them in its editor, press Ctrl+R and they run.

| The system's own source, in its own editor | NETWORK_TOOL: what is on your network |
|---|---|
| ![The editor](docs/pictures/editor.png) | ![NETWORK_TOOL](docs/pictures/network_tool.png) |

<sub>The network in the picture is made up. What NETWORK_TOOL finds stays on your PC, encrypted.</sub>

## Try it

> [!CAUTION]
> **Experimental, and entirely at your own risk.** sildenOS controls the hardware directly. It can lose your data and could damage the PC. **`install` erases the whole
> disk you choose.** Made on a Lenovo Yoga 6 (Ryzen 5 7530U); other PCs may work less well or not at all. Firefox needs an AMD processor.

1. Get the ISO from [Releases](https://github.com/instab0rk/sildenOS/releases/latest) and write it to a USB stick: `sudo ./write-usb.sh /dev/sdX`
2. Switch Secure Boot off, start from the stick and look around. Nothing is changed yet.
3. `install` puts it on a disk. Later, `update` gets the new versions.

Start+Space searches, Start+Enter opens a terminal, Start+B Firefox, and `help` shows the rest.

## Build it

    tools/deps.sh && tools/linux-image.sh && ./build.sh && ./run.sh      # Arch Linux; runs in QEMU

[Manual](docs/MANUAL.md) · [What is new](CHANGES.md) · [Licences of what is included](docs/MANUAL.md#licences)
