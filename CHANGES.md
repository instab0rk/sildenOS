# What is new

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
