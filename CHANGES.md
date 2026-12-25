# What is new

## 1.21
- `matrix`, `clock`, `plasma` and `hello` are programs now, in `/home/programs/built-in`. They are used as before; a `.wren` or `.c` file that you put there becomes a command as well. `/src/live` has only the interface itself.
- An upgrade keeps your versions of them in `/home/before-upgrade/programs/built-in`.
- The source is tidier: what comes from others is in `src/vendor`, fonts and firmware in `assets`, the tests in `tests/host` and `tests/vm`.

## 1.20
- The processor no longer runs at full speed all the time: its speed is limited by how warm it is, so that the laptop stays cool. `power` shows it, with the watts it uses.
- `power quiet` for cool and silent, `power full` for as fast as possible; `power auto` is the usual one.
- Firefox draws fewer pictures while another tab is open, and when it is hot.
- The fan gets help earlier: from 65 degrees, or from 56 when it stands still.

## 1.19
- SYSTEM is always the last tab, also while programs are running. PROGRAMS is F6 now, and SYSTEM comes after it.

## 1.18
- `update` looks for a newer SildenOS on GitHub, says what is new, and installs it: no USB stick needed. It becomes the next snapshot, so `rollback` brings the old one back.
- The Linux behind Firefox is only fetched when it has changed.
- Once a day SildenOS looks by itself and says so when there is something new; it never installs by itself. `update notify off` stops that.
- What `update` did before, keeping your own changes in /src as a snapshot, is now called `build`.

## 1.17
- The touchpad starts also when the firmware keeps asking the touch screen without end (Lenovo Yoga 6).
- Firefox opens without its waiting screen, on which it got stuck.
- `browser report` shows what Firefox and its Linux are doing when something hangs.
