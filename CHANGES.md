# What is new

## 2.33
- **Playing together in Steam**: games reach the other players through Valve's relays, or directly. Their packets (UDP) were refused, as only Discord was allowed to send any. Only answers from those that the game wrote to come in.
- Colours of a theme of your own in the config file, like `text = #40ff80`, are taken again. They were refused.
- **Alt+Tab** shows all windows on all screens and workspaces, with a small map of each screen. Tab goes on, letting go of Alt goes there; the mouse works too, and it works from games and other Linux programs.
- A Start+arrow pressed in the moment when a game opens does not put the game behind another window any more, and a game that is behind one says so.
- **Steam, Discord and Firefox can start with the PC**: SETTINGS, Startup programs, or B in PROGRAMS. Steam and Discord come after you have signed in and without their windows; their icons in the top bar show them.
- **The search window marks text** like the terminal: Shift and Ctrl with the arrows, Ctrl+A, C, X, Ctrl+Backspace, Ctrl+Del, and the mouse. The calendar's field does the same.

## 2.32
- LIGHTS has sliders for brightness, speed and the keyboard. What Claude Code asks to be built is built while the PC is locked, too.
- Friends and Settings in the menu of Steam's icon, and a game started from PROGRAMS, no longer bring Steam's main window along.
- Bluetooth: a device that connects at the very moment of switching off no longer counts as connected afterwards.
- **`kbflash`** puts a new firmware into a GMMK Pro keyboard (first version), without another PC: it saves the old one first, takes only files for that keyboard, and compares everything afterwards.
- A GMMK Pro keyboard with QMK firmware that has VIA switched on gets the main colour of the case lights, all over the keyboard, with a brightness of its own: `led keyboard 60`.
- The lights of the case and the keyboard go off while the PC is locked.
- Programs made for Linux see how busy the PC is: `top` and the like work, and `/proc/sildenos/load` says it in plain words, with memory, temperatures and the graphics card.
- **`led`** sets the lights in the case in few words: `led white`, `led static blue`, `led static vaporwave`, `led brightness 40`, `led off`. With `led theme` they follow the theme of sildenOS, another of its colours on each header, and change with it; `led fade` lets the colours run into each other along each strip.

## 2.31
- The network on the cable works again after a restart: the chip was set up before the firmware had started its own drivers.
- sildenWEB no longer reads beyond a text when a script makes a drawing (SVG) without any. Found by feeding it damaged pages and scripts.
- **The lights in the case**: LIGHTS (type it into the search, or `lights window`) sets colours and effects on the three ARGB headers and the plain one of Gigabyte boards, and can follow the colour of the theme. It asks newer strips and fans how many LEDs they have; for older ones, which cannot answer, you walk a white LED to the end once. The rainbow that such boards start with is switched off first.
- The small example program `hello` is called `hi` now: the command that shows the herring has the same name, so it could not be started any more.
- **Cable and Wi-Fi at the same time**: `cable 10.0.0.1/24` gives this PC an address of its own on the network cable, for devices that hang on it without a router, while Wi-Fi goes on leading to the internet. ssh to them is open, nothing else, and they cannot connect to this PC.
- **Sharing a game in Discord is meant to stutter no more.** What a call sends had to wait until a whole picture of the game was drawn, and left in clumps; Discord took that for a slow line and sent only a few pictures a second. It goes out in between now. Fewer pictures are copied for it too.
- The themes sakura, paper and pocket are gone: their light backgrounds were hard to read. Seventeen dark ones are left, and you can still add your own. Who used one of the three gets another theme.

## 2.30
- **Voice channels in Discord connect.** Discord asks its voice server at a port of its own (2087 and four like it), which the firewall refused. Discord alone may use them now, and only to servers in the internet.
- **Discord can show a screen in a call.** sildenOS asks which one, SHARING stands in the top bar all the time, and a click there ends it. Whole screens only so far, without sound.
- **Each screen has nine workspaces of its own.** Start+1 to 9 and Start+Ctrl+Alt+arrows change the screen with the keys; the other ones stay as they are. When a screen goes off its windows come to the one that stays, and they go back when it is there again.
- **The names of microphones and outputs** really appear in Discord and other programs: in 2.29 the sound server could not read them.
- **Start+E** opens FILES.
- **Icons of Steam and Discord in the top bar** while they run, also when their window is closed, and of Firefox when it goes on without one. A click shows the window; the right button gives Open and Quit, and for Steam its library, friends, store, downloads and settings.
- **PROGRAMS shows all programs on the PC**: Firefox, Steam, Discord, the games that Steam has here or on another drive, and programs for Linux in `/home/apps`, `/home/downloads` and `/home/.local/bin`. S looks for new ones, Enter starts one, U uninstalls it after asking whether you are sure. The search window (Start+Space) has them first, and SILDSCOPE calls them programs.
- **The top bar in the middle** of a wide screen: SETTINGS, "Top bar", or `topbar centered`.
- **The terminal begins in `/home`**, not in `/src` with the source of the system; `cd` alone goes there too.
- **Editing in the terminal**: Ctrl with the arrows goes a word at a time, Shift marks, both mark by words; Ctrl+Backspace and Ctrl+Del delete a word, and what you type or paste takes the place of what is marked. In Claude Code the two word keys work as well.
- **Ctrl+Alt+Del** opens SILDSCOPE, as Ctrl+Shift+Esc does.
- `neofetch` says in MB how much memory is in use.

## 2.29
- **All keys work in games.** sildenOS describes its keyboards (US, Norwegian, Apple's) to programs, and left out the names of the levels. The X server that games use then took every letter and number for a key without a meaning: only Space, Esc and the like did something.
- Games as windows go on drawing as large as before, and their picture is made smaller. The pointer does not leave the picture of a game that hides it.
- **Keys and movements fetched by sildenOS itself** (`keyboard usb fast on`): the PC's firmware asks a keyboard for its next report only after it has dealt with the last one, which comes late while a game runs. What is pressed and let go meanwhile never arrives, and a mouse is heard a hundred times a second at most. Now the USB controller can fetch them by itself, as often as the device wants it. A device that is not heard that way goes back to the firmware by itself within ten seconds.
- **Microphones on USB**, and boxes with a socket for one: programs, Discord and `record` can listen to them. They have to speak version 1 of the standard for sound on USB, as most do. They may hang at a hub.
- **Start+arrows lead to the next screen**: at the edge of a screen the keys go over to the window on the one that stands there, as Start+Shift+arrows do with the window itself. Also from an empty screen, and from a game that fills it.
- **Keys go to the window that is typed in, also with two screens:** a key that came while the other screen was being drawn went to the window there. Beside a game letters were missing in the terminal, and the game got them.
- **The keys can follow the pointer:** SETTINGS, Mouse and touchpad, "Keys follow it", or `mouse follow on`: the window that the pointer comes into gets the keys without a click. Off as it comes.
- **Microphones by their names**: Discord, Firefox and other programs for Linux list every microphone with its real name, and choosing one there makes sildenOS listen to that one. The standard entries say which microphone and which way out they lead to. Where the sound comes out is still chosen in sildenOS.
- **The mouse wheel in programs in a terminal**: a program that understands the mouse, such as Claude Code, gets the wheel itself and scrolls its text. Before, it got the arrow keys, which went through what had been typed earlier.
- **Workspaces one after the other**: Start+Ctrl+Alt+arrows no longer leave out the workspace that another screen shows. The keys go over to that screen, as with Start and its number.

## 2.28
- **Windows for programs of your own.** A program for Linux that is started in a terminal can open windows now, as Firefox, Steam and Discord do. They come beside the terminal as `WINDOW`, `WINDOW 2` and so on, without taking the keys from it, and Start+Q closes them. Pictures of windows only come to the screen when they are complete, against flickering.
- **Network cables in Realtek's ports** (RTL8111/8168 and RTL8125) work with sildenOS's own driver, also where the firmware does not drive them.
- Downloads: a server that names its abilities in another order is understood when something gets lost, more than eight gaps are kept apart, and one connection may have 1 MB on the way.
- **DirectX 12 on an NVIDIA card:** programs can show the card a part of their own memory now. Ray tracing, CUDA and optical flow need a second driver of NVIDIA's that is not there yet, so games are not told of them. Programs also find the processor's cores and caches in `/sys`, without which a large game ended at its start. The card can be shown all memory of the PC, not 4 GB, and when NVIDIA's library asks for an address of the card that it forgot to give back, the driver frees it instead of refusing. Locks with priority inheritance (`FUTEX_LOCK_PI`) are there now: NVIDIA's library went on without any lock where they were missing, and two threads of a game at once tore its lists, which ended it. A signal that comes just when a waiting call ends does not spoil its answer any more.
- **Games in Steam get the whole screen**, to its last pixel, when they open their window. Start+F makes them a window among the others, and back. Start+Shift+F changes their shape there (as wide as the screen, 21:9, 16:9), Start+Shift+R lets them draw half as many pixels each way; the picture keeps its shape and is made as large as fits. They can hold the mouse: the view goes on turning where the pointer would stand at the edge of the screen. While Start is down it is free. The arrow is not seen where a game hides it. What sleeps is not looked at again and again, which took most of the time while a large game ran.
- **Floating windows, and windows that change the screen:** Start+Shift+arrow at the edge of a screen takes the window over to the one that stands there. Start+V lifts a window above the tiles, and puts it back. Start and the left mouse button move it, Start and the right one change its size. Start+Q twice ends a game that hangs. Ctrl+Shift+Esc shows SILDSCOPE in the middle, above everything.
- **The first game out of Steam's library starts:** a small one for Windows, through Proton, from a library on a Windows drive. Steam starts games through helpers for its container, one of them a program with 32 bits; they are left out now. A game whose Windows folder comes from another Linux gets a new one; the old one is kept beside it, and `users` with the saved games stays.
- **NTFS drives are always read by sildenOS itself.** Some PCs have a driver for NTFS in their firmware, and sildenOS took that one first. On a real PC it gave wrong data for a large file of a game, which then crashed at its start.
- **Programs find their files much faster.** To list one folder sildenOS looked at every file it knew of, and everything else waited meanwhile: with Steam and a large library nearly all of the time, so that its downloads stood still at "Preallocating". Now every folder knows what is in it: with 100,000 files 0.3 instead of 1200 microseconds.
- **Wi-Fi of the MT7902 starts sooner.** The card often does not answer a command, above all the first ones after its start, and sildenOS waited three seconds for each and then gave up. Now they are sent again, the card's signs are answered, and when its program reports an error the card is started again at once.
- **The guard of an NVIDIA card** that shows sildenOS lets it take 360 W and get 85 °C warm, for games. Until now it ended the driver at 150 W and 75 °C, and the screens with it.
- **Claude Code can open with the PC** and go on with the last chat: SETTINGS, Startup programs, or `claude boot on`.

## 2.27
- **Wi-Fi and Bluetooth of the MT7902 start in the right order.** They are one chip, and it takes the program for Wi-Fi only while its Bluetooth does not run yet. Until now that was luck, and since 2.26, which starts a second sooner, such a PC could stay without Wi-Fi until `bluetooth off`. Now Wi-Fi goes first, and Bluetooth rests for a moment when Wi-Fi has to be started again.

## 2.26
- **A window that is moved is taken up**: Start and the left mouse button make it smaller, it floats above the others, hangs on the pointer and drops into its place when you let go. A bright empty frame shows where that is, and a window that has to make room is seen to go.
- **Claude Code**: text can be chosen in its text box: Ctrl+A for all, Shift with the arrows, Home and End, and with Ctrl word by word. What is typed or pasted next takes its place, Backspace and Delete take it away.
- **`claude folder`** says where Claude Code starts. It no longer starts in `/home` itself, where it asks about trust every time.
- **Pictures in the terminal**: two programs can send theirs at the same time (one of them was lost), a large one arrives at once and not after seconds, and a picture that changes no longer blinks.
- **Files are quicker.** sildenOS asks an NVMe drive itself, for many things at once, next to the firmware's driver, which does one after the other. For reading only, after comparing both ways; `disk` shows how it is going, `disk test` measures, `disk own all` adds writing, `disk own off` leaves everything to the firmware. A question about a file no longer waits for a round of everything else, and while one 4 MB of a large file is handed over, the drive already brings the next. Large files are written 4 MB at once too, and their sums are made on all cores. A new file no longer waits until the drive has all of it for good: everything becomes true in one step, a second later, every five seconds while something writes all the time.
- **The source is on STDfs**, where `/home` is: `/src`, and the source of every new snapshot. The first start copies it, compares every file and only then uses the new place; no partition changes. The old copy on FAT32 stays for older snapshots until `stdfs tidy`. Kernels, settings and the password stay on FAT32, which the boot manager and safe mode read.
- **Disks have numbers**, and everywhere the same: in FILES, `disks`, `disk` and `drives`. What is on a disk is 2.1, 2.2 and so on (`drives add 2.1`). FILES has a box for each disk, with its model and everything that is on it, and also shows those of which nothing is open. The system opens as its two partitions there, STDfs and FAT32 (`/drives/sildenOS`), only to look at.
- **STDfs keeps the order after a power cut.** When much had piled up, a file that was still open could miss its last piece (up to 1 MB), while something newer was there. And a drive that is nearly full says so before it takes what does not fit.
- **Wi-Fi**: a card that does not answer at the start is left alone for two seconds and started anew, in place of five more resets that never helped.
- **NVIDIA**: when a program ends in the middle of its work, the driver gives back at once what it had.
- Tried with tests that run without sildenOS. Programs made for Linux have drawn with a real RTX 5080 through NVIDIA's Vulkan.

## 2.25
- **Pictures in the terminal.** Ctrl+V gives a picture on the clipboard to Claude Code, straight from memory: no file is written, and only the program in which you pressed it can read it, for 20 seconds. Programs for Linux can draw real pictures between the letters (the kitty graphics protocol), so what you send and what Claude Code opens is seen in the chat.
- **Claude Code**: an add-on comes along (names and colors for who says what, pictures, `/chats` and `/details`, what is being worked on) and goes into `/home/.claude/skills/silden-chat` once for each version; delete the folder to be without it. Shift+Enter is a new line. "Claude active - local" or "remote" stands in the top bar while it works. Long text no longer overwrites itself: letters of several bytes were cut in two on their way.
- **Claude Code can build sildenOS and ask for a restart**, once you have typed `claude build on`. It is off otherwise. The build goes on in the background and becomes a snapshot of its own; what you changed in `/src` is kept first. A restart is announced for 10 seconds, and any key or click stops it. Only Claude Code started with `claude` in a terminal can ask.
- **A new terminal begins with a herring**, for "silden" is Norwegian for "the herring", and beside it what PC this is. `hello` shows it again, `hello off` leaves it out. Going from a terminal with a program to one with a prompt no longer writes the prompt once more.
- **SILDSCOPE is easier to read.** One bar for each thing with its value right behind it, the processor over the last minutes, and graphs that all have the same scale. Firefox and Steam had one graph together, K on Steam closed Firefox when both were open, and the threads that run Linux programs were counted twice.
- **Apple's Magic Keyboard works over the cable.** A real one (05ac:029f) takes every request and sends no key by itself. So as long as that is so, sildenOS asks it which keys are down, many times a second.
- **Windows**: the bar at the bottom is gone and every window is a line higher; what it said stands in the top bar for some seconds. Moving a window with the mouse shows where it lands while you still hold the button, with what is in both windows. The next workspace is Start+Ctrl+Alt+arrows now, and Ctrl+Shift+arrows belong to the programs again. Screens that stand above each other do so right from the start, no longer only after Settings was opened.
- **Steam**: less waiting for files while it updates itself, also for Firefox with its video; finding a name took 168 microseconds in a test with about 4000 files and takes 3 now. And no more "Failed to load steamui.so" at its first start (tried with a pretended Steam).
- **FILES begins with the drives**: a bar for each shows how full it is, also for USB drives and those you added, and from there you go on. `G` changes between the list and folders, `P` goes back to the drives, and the room that is left stands above every folder. **Logs cannot fill the disk**: when those of programs are more than 20 GB together, the oldest go (`logs`, `logs limit <GB>`). Chats with Claude Code and your own folders are never touched. Also: `cp -r folder/. other` works, memory that had been given back is no longer written to after a folder got another name, and a pipe that is moved between /home and /tmp no longer stops sildenOS.
- **Wi-Fi** is no longer left off because the PC was restarted while the card was still starting, a card that did not start is tried again later by itself, the screens on an NVIDIA card wait for it (starting both at once kept an MT7902 from answering), and a hidden network is found more often at the start: sildenOS remembers the access point and the channel.
- **NVIDIA**: the temperature of the card stands in the top bar and, with power and fan, in SILDSCOPE, while NVIDIA's driver runs. The card is looked at first, and left alone when it still has memory locked (`WPR2`). A restart after the driver was used takes the power away for a moment, where the PC can do that. **The driver starts on a real RTX 5080 again:** the slot above the card did not hand on what the card asks of memory, because the firmware switches that off when its own driver goes, so the card refused every start (`0x177`). sildenOS switches it on now, as Linux does. Tried with two screens, 5120x1440 at 240 Hz over DisplayPort and 1920x1080 at 144 Hz over HDMI. When it started by itself with the PC, its display part once waited 10 seconds for the card while nobody looked after the card, so the guard ended it and the PC started anew; now that goes on during such a wait, and it starts by itself again. The cores of the driver and its guard no longer count as busy while they sleep. Programs made for Linux that you start in a terminal can talk to the driver (`/dev/nvidiactl`, `/dev/nvidia0`), without any special rights; they can reach its memory too, which NVIDIA's Vulkan needs to draw. Firefox, Discord and Steam do not see the card.
- Tried: the terminal, its pictures, files, the drives in FILES, the limit for logs, what programs get of NVIDIA's card and SILDSCOPE with tests that run without sildenOS. On a real PC: it builds itself and starts, Claude Code builds it and restarts the PC, the herring is there, the Magic Keyboard types, pictures are pasted, NVIDIA's driver starts by itself with two screens, and NVIDIA's own `nvidia-smi` shows the card. **Not tried on a real PC yet:** programs that reach the card's memory, Wi-Fi that waits or is tried again, windows that move with what is in them, and the first start of Steam.

## 2.24
- **This PC stays connected to Claude Code.** `claude connect` is needed once. From then on the PC connects by itself after every start, when you have signed in, and again when the connection drops; claude.ai/code can choose it all that time. It runs in the background and the terminal is free again. `claude disconnect` ends it, `claude status` says how it is.
- **A window for that**: `claude window`, in SETTINGS under Programs, or typed into the search.
- **The terminal is a real one for programs made for Linux**: they can move the cursor, erase, scroll parts and have a screen of their own. So `claude` shows Claude Code itself, and what was printed again and again below itself stays in its place. Shift+Tab, Ctrl with the arrows and pasting of several lines arrive as such programs expect it. Colors become the nearest ones of the theme.
- **Apple's Norwegian keyboard: `keymap no-mac`**, also in SETTINGS and when installing. It counts in Firefox, Discord and Steam too, from their next start on. Both Option keys write the third characters, such as `|` `[` `]` `{` `}` and the backslash.
- Tried in virtual PCs: the connection with a stand-in for Claude Code that signs in, drops and ends like the real one, and the real one as far as its first page. Not tried: a real Apple keyboard.

## 2.23
- **The screens on an NVIDIA card did not start when other programs had been running for a while:** "there are no 15 MB of memory below 2 GB". The driver's place in memory is now kept from the moment the PC starts, when there is such a card.
- **They did not come by themselves at the start of a fast PC:** the card was looked for before the PC's tables had been read, so it was not found, and nothing said so. The tables are read first now, and the log says it when there is no such card.
- **Windows follow the mouse while you resize them** (Start and the right button): Firefox, Discord and the windows of Steam take on the new size all the time, not only when the button is let go. Firefox's old picture is no longer repeated beside itself.
- **The window you work in comes first.** Firefox hardly reacted while Steam updated itself: both had to wait for the processor for the same time. Now the window that has the keys is served before the others, which still get a part.
- **The PC no longer stands still while a program writes many files.** When Firefox wanted to read a file that was still on its way to the disk, everything before it was written first, and meanwhile neither keys nor the screen were looked after: up to half a minute in a virtual PC, for example while Steam updated itself. Such a file is now read from memory, the main core never works on it for more than some milliseconds at once, new files need fewer steps, and with much memory more of them may wait. Where /home is not on STDfs but on the old FAT partition, a program itself can still wait for some seconds.

## 2.22
- **NVIDIA's driver comes with sildenOS now**, and only does something when a card with the chip GB203 (RTX 5080, RTX 5070 Ti) is in the PC. It is built from NVIDIA's open source (MIT and GPL). Two programs that the card itself runs belong to NVIDIA and still come with `steam install nvidia`.
- **The card's screens light up by themselves when the PC starts**, before the login page. Keep a picture once with `gpu native screens` and Y, and from then on it is so. `gpu native auto off` stops that.
- **When something goes wrong, it does not go wrong twice.** If the PC stops while the card is being started, or within 20 seconds after it, or the card gets too hot, the next start leaves the card alone and says so. Safe mode never touches it.
- **All monitors can be plugged into the card, with none at the motherboard.** sildenOS takes the card over from the firmware then. When the card's screens have to end, what is open is saved and the PC starts anew, because there is no other screen. A monitor that is switched off is waited for, however long that takes. Tried in virtual PCs with pretended cards and with a card that the firmware really drew on; not yet with a real NVIDIA card.
- **5120x1440 at 240 Hz over DisplayPort works on a real RTX 5080:** 240.85 pictures a second counted, 31 degrees, 32 W. Two monitors at once on a real card have not been tried yet.
- The two processor cores that look after the card sleep while there is nothing to do, on processors from AMD. Until now both were always fully busy.
- `update` and `tools install` work while the card shows sildenOS.

## 2.21
- **A monitor that hangs upside down: `monitor turn 2`**, or Start+Shift+M, Turned. Each monitor is turned by itself, and that is remembered for it, wherever it is plugged in. On a desktop PC Start+T turns the monitor that the keys are on. Until now only the first screen could be turned. The login page and the boot menu are turned as well.
- **The first real picture from sildenOS' own NVIDIA driver:** an RTX 5080 showed the desktop over HDMI, 1920x1080 at 144 Hz, for two minutes, and was given back properly.
- **A monitor at the card may go away for a moment.** A large one (5120x1440, DisplayPort) did that 0.7 seconds after its first picture, as many do when they wake up, and sildenOS gave up at once. Now it waits up to 12 seconds for it to come back, and the 15 seconds for the question begin anew then. Tried with a pretended monitor that does the same; not yet with the real one.
- `log cards` has all that a monitor says about itself (without its serial number), for finding out why a size is missing.
- SETTINGS does not speak of "the laptop" on a desktop PC any more; the screens have their names there.

## 2.20
- **sildenOS' own NVIDIA driver has run on a real card for the first time:** an RTX 5080, for 5 seconds with `gpu native look 5`. It gave its name, 31 to 32 degrees and 32 to 46 W, and was given back properly. No picture yet: the screens on the card have still only been tried with pretended ones.
- NVIDIA's driver is told the date now. It always got 0, complained about that with each message to the card ("Assertion failed: ... ts_start != 0"), and could not set the card's own clock. That needs a newly built `driver.snv` for parts of a second; an older one works too.

## 2.19
- **Steam finds the games on your Windows drive.** `drives` shows its number, `drives add <number>` adds it, and from its next start on Steam has the libraries on it. The drive is only read: what Steam and the games change goes to the disk of sildenOS. Steam sees the folders with its games and nothing else of the drive. Tried with a pretended Steam and a real NTFS drive in a virtual PC; not with an account and a real game.
- Programs for Linux are told how much room there really is on the disk. Until now it was always 32 GB, so Steam would not have installed a larger game.
- Put right in the files of such programs: a folder could be moved into itself and was lost then; `cp` left out files that had just got another name ("replaced while being copied"); and changing the owner or the time of a link changed what it leads to.

## 2.18
- **Every window of a program is one of sildenOS' own windows now.** Steam, its friends list and the news, a second window of Firefox: each has a frame with its own title, and can be moved, resized, sent to another workspace and closed like any other. Until now they lay on top of each other in one tab, and Steam's were in a black desktop of their own.
- A new window comes beside the one of its program, and gets the keys only when that one had them. Small windows that belong to another one, such as a question, stay in the middle of it.
- Start+Q closes only the window that has the keys, when the program has more than one. With the last one everything is as before: the program goes on out of sight.
- For Steam's graphics a new file is fetched once (75 MB).

## 2.17
- **Swap space that grows and shrinks by itself: `swap auto`.** It takes no room while there is enough memory, borrows 256 MB more of the disk whenever programs need it, and gives it back after a minute without need. Nothing is partitioned, and no file is made: STDfs lends free room and the disk never notices, also not after a power cut. When the disk gets full, your files go first. It is off until you switch it on, here or in SETTINGS.
- When the memory and the swap space are both full, the program that uses the most ends, and not the one that happened to ask last. A message says which.
- **After installing from the USB stick or the .iso the menu comes back by itself**, with Restart chosen. Before, a line waited for Enter and threw away whatever was typed, `reboot` too. What was typed there works now as well, when something went wrong.
- `restart` does the same as `reboot`.
- **Firefox, Discord and Steam were closed when the connection to the network went away**: "offline" begins with "off", and was taken for the word that ends them. That has been so since 1.82.

## 2.16
- **`steam` is the Steam that runs directly on sildenOS now**, as Firefox and Discord do, without a virtual PC. It is fetched from Valve the first time, and you sign in once more. Tried so far: up to its window for signing in. Not tried: signing in, and a game. Everything is drawn by the processor until sildenOS' own way with the NVIDIA card is ready.
- The first start needs no restart any more after the graphics were fetched: Firefox that only waits in the background makes room by itself.
- **The Steam in the virtual PC is not developed any further.** Nothing of it is deleted: `steam old` still starts it with its games, and `steam old remove` takes it away. It goes for good when NVIDIA's files can be fetched without it.

## 2.15
Before sildenOS' own way with an NVIDIA card (`gpu native`) meets a real one, its code was read through twice, independently, for what could harm the card or the PC. What that found is put right here. **All of it was tested with pretended cards only, and the driver file is still not part of the release.**
- **Ctrl+C during `gpu native look` left the card without anybody looking after it**, and the PC would have started anew by itself a minute later. Now it ends the look properly, and when the command itself crashes the card is given back all the same.
- While the driver runs, `cores` and other commands that would stop it say so and do nothing. Long copies no longer make the guard, or the firmware's clock, think that sildenOS hangs: that could have restarted the PC in the middle of writing.
- **Values for the power that are missing or do not change any more** count as missing. The screens on the card are then switched off, and `gpu native look` says that only the temperature is watched.
- When NVIDIA's driver itself says that it cannot go on, the card is cut off at once.
- When sildenOS hangs for good and the firmware does not notice, the guard starts the PC anew. A processor core that does not stop any more is not waited for.
- **sildenOS' sound reached for the card's HDMI sound while the card belonged to Steam.** It leaves devices alone that were given away.
- After a card was cut off, nothing can write its settings any more, and other numbers on its bus reach no memory. Memory that a device may still be using is not used again when the IOMMU does not answer, also not after Steam.
- Steam's Linux does not touch the card when sildenOS was too busy to answer its first question.

## 2.14
- **Steam without the virtual PC, to try out:** `steam direct` runs Valve's own client directly on sildenOS, as Firefox and Discord run, also on Intel processors. Tried so far: it installs itself, and its window for signing in with the QR code comes up. **Not tried yet: signing in, and any game.** The processor does all the drawing. `steam` still starts the one in the virtual PC, and the two share nothing.
- What Steam needs for that (an X server and graphics, 77 MB) is fetched from the release the first time, and `update` keeps it up to date.
- Firefox, Discord and Steam cannot reach each other's shared memory, semaphores, messages or processes.
- **A program for Linux that had ended could still be asked what it may see**, while the next one was starting. That was memory no longer in use, and in tests of this version it could stop everything that runs for Linux.
- When something crashes on another processor core, `log` now says in which part of sildenOS, and who called it.
- In programs written in JavaScript, `Date.now()` and `new Date()` were far in the past: a thousandth of a second counted as a millionth of one.

## 2.13
- **Discord.** `discord` opens a tab for Discord's own program for Linux. It runs directly on sildenOS, beside Firefox and as Firefox does: no Linux underneath and no virtual PC. The first time a button fetches it from Discord. Tried so far: installing, the page for signing in with its QR code, typing, the clipboard, and both programs side by side. **Not tried yet: signing in, calls and its sound.** Chromium's own inner sandbox is switched off in it; please read "Safety" under "Discord" in the manual.
- **The microphone of Bluetooth headphones.** It is off until you switch it on in DEVICES, and the headphones only go over to a call while a program really records. Tested with a pretended headset so far.
- **Keys that had to wait came in the wrong order.** When the PC was busy for a moment, F1 waited while the letters after it still went to Firefox. Now every key goes where it would have gone if nothing had been busy, with Shift and Caps Lock as they were when it was pressed.
- Two screens are no longer drawn anew each time while only one of them has its wallpaper, and empty parts of the screen are drawn in one go.
- **The desktop on the NVIDIA card's own connectors** (`gpu native screens`), each screen at its real size and rate. It has only run with pretended cards and screens, and NVIDIA's driver for it is not part of the release, so the command refuses for now.

## 2.12
- **Everything stood still while the Bluetooth chip started, 21 seconds on one PC.** Its program now goes to the chip in small pieces in the background. Where the firmware's USB driver is slow, sildenOS' own driver takes the chip over, which should be much quicker.
- **Bluetooth starts with the PC** once a chip has worked there, behind the splash screen, and nothing waits for it. A start that never ended is not tried again by itself.
- **Headphones that were found, but whose channel for sound did not open.** They are asked several times now, and stay paired if it still does not work. A firmware that never brings what they answer is noticed. `log bluetooth` says at last what went wrong; until now it said nothing at all.
- The command `hardware` took the sound away from Bluetooth headphones for good.
- **A keyboard that is plugged in while sildenOS runs no longer stays dead when it is slow to answer.** sildenOS watches the USB ports itself, and starts a port again when the PC's firmware takes no notice. If one still does not type, click on the power symbol and LOOK FOR KEYBOARDS, or on the line on the lock screen. `log usb` tells what happened.
- Keyboards that only have a report of their own work now, also with keys and a mouse in one part.
- **The PC could crash while Firefox was running.** When a program ended one direction of a connection and the other side then closed it, memory that was still in use was given back.
- **Microphones.** sildenOS listens, and so do programs for Linux such as Firefox. `sound input` lists and chooses them, `record` records. **MIC** stands in the top bar while something listens, red when it hears you. It works with microphones on the sound chip, not yet with USB microphones, those of Bluetooth headphones and in Steam.

## 2.11
- **Windows games did not start with the NVIDIA card**, they ended after a few seconds without a window. Some of NVIDIA's files come so that only the administrator may read them. Proton copies them for every game, was not allowed to, and broke off. They can be read now, also those that are installed already.
- `log why:` looked into the wrong one of Steam's two logs, so the reason was not in it. It reads both now, and shows the last lines of Proton's own log.

## 2.10
- **A black STEAM tab at the first start.** Steam fetches about 500 MB from Valve then and unpacks them, and has no window all that time. The tab now shows how far it is, until Steam's own window is there.
- A connection that stands still while Steam is fetched is given up after 30 seconds and tried again. If it cannot be fetched, a message says why. Until now it could wait for ever. Fetching that was cut off in the middle is begun anew at the next start.
- What goes wrong while Steam updates itself is in the log at once (`log steam:`).
- **A game that does not start:** when one ends without ever having opened a window, what Steam wrote about it is in the log (`log why:`). `steam trace` starts Steam so that Proton writes down what it does, and that is there too. Numbers of accounts are left out.
- `log <word>` no longer repeats what an earlier `log` wrote.
- The manual: Steam's Linux has drawn with a real NVIDIA card (RTX 5080, Vulkan).

## 2.09
- **"only 16004 of 16010 MB of memory were to be had": the memory was there all the time.** What was short were the tables of the IOMMU, which say which memory the NVIDIA card may reach: four pages too few for 16 GB, and more for larger sizes. 2.07 and 2.08 looked for the fault in the wrong place. The tables are now tried with up to 128 GB.
- If they should ever be too small again, the message says so.

## 2.08
- **"only 16004 of 16010 MB of memory were to be had", right after a restart, on a PC with 32 GB.** This did not help, see 2.09. With the NVIDIA card the memory is taken in pieces of 1 GB now, which also works with a firmware that does not join small pieces again.

## 2.07
- **"not enough memory" when Steam started with the NVIDIA card, on a PC with 32 GB.** With the card, Steam's Linux takes all its memory at once, and sildenOS asked for everything but 2 GB. Now it is half of the PC's memory at most, and an eighth of it always stays free for sildenOS and Firefox. The card was never started in that case.
- When memory is short, the message says how much there was and what helps.

## 2.06
- **Typing stopped on every keyboard, until a restart.** Receivers of mice and game controllers often say that they are a keyboard too. sildenOS asks each of them for the simplest kind of report, and took for granted that it gets that. One that sends another kind could be read as Shift, Ctrl, Alt or the Start key, held down for good, also on the real keyboard. Now the device's own description decides. Seen on a PC with a wireless gaming mouse, whose keyboard part held Ctrl.
- **A key such as Shift that another device holds for 20 seconds** no longer counts once you type on your keyboard. `log usb` names the device.
- `keyboard` shows which device holds such a key, and `log usb` how many reports a device had sent when it was pulled out.

## 2.05
- **The first look at a real GeForce RTX 5080 worked**: NVIDIA's driver started on it, and its values came each second (35 degrees, 17 W, the fans standing still). Only its end was not proper: the driver was never taken out, because Steam's Linux has no `rmmod`, and the PC was switched off, as it should be then. Now the kernel is asked directly, and it is tried for 25 seconds when something still has the card.
- The same for `awk`, which would have been missed when Steam gets the card: `/dev/nvidia-uvm` was not made.
- `log gpu` says how long the driver took to let go, or how many still had it.

## 2.04
- **`gpu check` finds out better which card draws the screen.** It asked only whose memory begins nearest below the picture, and could so blame the NVIDIA card when the processor's own graphics keeps its picture in the PC's memory. Now it asks the firmware, and an address only counts when it lies in the window of a card. It shows where the picture is. If one of the two points at the NVIDIA card, the card stays refused.
- **`gpu test` soon after another one** says how many seconds the last one still counts down, instead of asking to close Steam.

## 2.03
- **Files that suddenly could not be read or written, on a PC with 32 GB of memory or more.** The disk was most likely well: on a desktop with 32 GB the firmware refused, at once, to move data to and from certain parts of the memory, and what lay there was chance. `/home` then stopped taking files, and Steam's Linux could not start its programs. What the firmware refuses is now done once more through memory that every firmware can use. Tried with a pretended firmware that refuses it, not yet on that PC.
- `log disk` shows when that happened, where in the memory, and whether the second way worked.
- **`steam install nvidia` says what was wrong first**, not what followed from it, and says so when the disk was the reason.
- **A screenshot that cannot be saved** says why, instead of guessing that the disk is full.

## 2.02
- **Wi-Fi after a restart, for the MT7902, once more.** The resets of 2.01 were not enough: the card came back at one start and not at the next. Now its whole slot is reset, before a restart and at every start, which is the nearest thing to taking its power. If it still does not answer, it is tried up to six times in different ways, for about a second each instead of three. Not yet tried on the real card.
- `wifi log` shows which way worked, and in what state the card was found.

## 2.01
- **Wi-Fi after a restart, for the MT7902 on desktop boards.** On a Gigabyte B650E EAGLE WIFI6E it worked until the first `reboot`, and then the card did not answer any more. Now sildenOS resets the card before a restart. When a card does not answer, it is reset and tried twice more, the last time with its power off in between. Not yet tried on the real card.
- **`steam install` no longer says "the disk is full" when it is not.** It says what the firmware answered and at which place, and tries again in small pieces.
- **If the firmware cannot write Steam's Linux at all, it goes to `/home`**, which sildenOS writes without the firmware's file system.
- `update` and `tools install` write the same sturdier way.

## 2.00
- **An NVIDIA card can be lent to Steam: a first trial, and nobody has tried it with a real card yet.** For desktops with an AMD processor whose own graphics shows sildenOS. Steam's Linux gets the card and NVIDIA's own driver, sildenOS stays shut off from it by the processor. All of it is off until you type `gpu allow`; without that, nothing on your PC changes.
- **A guard for its temperature.** Least power, temperature, fan and power in the top bar, and everything that uses the card is ended at 75 degrees or when the values stop coming. sildenOS watches the guard, and switches the PC off when nobody looks after the card. `gpu test` plays faults with a pretended card.
- **Follow the steps.** The manual has them under "The first trial, step by step": the plug, the monitor's cable, the guard, then only a look at the numbers. Games come on another day.
- **Direct3D 9 to 12 from the card to the screen** go through a small Vulkan layer of sildenOS. Tried with Proton, drawn by the processor.
- **`claude connect` can read the log of sildenOS**, only for reading: this start, the one before, the last one that did not end properly, and Wi-Fi (`/proc/sildenos`). Firefox cannot.
- **The log is longer**: 256 KB of this start instead of 32. While the card is in use it is saved every second.
- **Steam's Linux ends within 14 seconds**, also when a program in it does not listen.

## 1.99
- **Swap space.** When memory gets short, what has not been used for a while goes to the disk: `swap 8` gives it 8 GB, `swap off` takes it away again, and it is in SETTINGS under Power and cooling. It is off until you switch it on, and needs `/home` on STDfs.
- **It is for Firefox, other Linux programs and Steam.** Nothing is written as long as there is enough memory. In a virtual PC with 3.5 GB, 7 large tabs stayed open instead of 4. A program that constantly needs more than there is gets very slow.
- **What goes there is encrypted**, with a new key at every start that is never stored. No partition is touched, and snapshots and updates never contain it.
- **`web <address>` works more than once.** After the first address, all later ones were lost until Firefox was started again.
- **Programs for Linux that stop one of their own threads no longer hang when they end.** That was the reason for it.
- With swap on, Steam's Linux gets half of it. Tried with a test program in virtual PCs, not yet with a real game.

## 1.98
- **Bluetooth works while a dock is plugged in.** On laptops where both share a USB controller, sildenOS asked you to unplug the dock. Now the chip is used beside the dock, whose keyboard, mouse, drives and network go on as before. On a Yoga 6 AirPods Max connect that way; sound beside a dock was only tried in virtual PCs so far.
- **A dock may be plugged in later, too.** Bluetooth is away for some seconds then, and comes back by itself.
- **If a USB controller does not allow that, nothing changes**, and sildenOS asks you to unplug the dock as before. `bluetooth report` says why.

## 1.97
- **AirPods Max play.** They were connected, and their wheel worked, but nothing was heard: they take a little over a second to start, and sildenOS had stopped listening for their answer by then. Tried with real ones on a Yoga 6.
- **Videos in Firefox no longer lag with Bluetooth headphones.** Too little sound was kept ready for them, so the clock that a video follows went at a third of its speed.
- **Headphones that do not start are asked again**, and after the third time the connection for the sound is made anew. `bluetooth report` and the log say what they answered.

## 1.96
- **Choose where the sound comes out.** `sound output`, quick settings and SETTINGS list the loudspeakers, the headphone socket and Bluetooth headphones. It changes while something plays, and is kept after a restart. HDMI and DisplayPort are listed, but cannot play yet.
- **DEVICES, a program for everything in and on the PC.** Switch sound outputs, Bluetooth, Wi-Fi, keyboards, mice, the touchpad, screens and drives on and off as you like. It is remembered. Type `devices`, or find it with Start+Space.
- **You cannot lock yourself out.** The disk of sildenOS and the only screen have no switch, it asks before the only keyboard goes, and safe mode takes no notice of what is off.
- **Bluetooth headphones get their volume from sildenOS**, and their wheel and play button work. `bluetooth connect` and `bluetooth disconnect` are new. Tried with pretend headphones only.
- **The microphone of a Bluetooth headset stays off**, so the sound keeps its good quality. Talking through one is not possible yet.

## 1.95
- **Steam has a window of its own, STEAM, beside Firefox.** Both run at the same time and both are heard. Closing one leaves the other alone.
- **A program that waits no longer holds up the other terminals.** Every terminal runs its own program for Linux: while one waits for a code or works for long, open another and go on there. Commands of sildenOS itself, such as `update`, still go one at a time.
- **Start+Q closes, Ctrl+Q does not.** Start+Q ends a game and leaves Steam open. Ctrl+Q goes to the game like any other key, and does nothing in Firefox and Steam. `browser close` closes Firefox for good.
- **Start+F during a game gives F1 to F12 back to sildenOS**, until the game has the whole screen again.
- **The tools can use the test link.** From a PC with sildenOS another one can be tested: `python3 tools/testlink.py`. If you have the tools, `update` fetches their newer version (about 57 MB).

## 1.94
- **NTFS, the file system of Windows, can be read.** A USB drive with it is a folder in `/usb` like any other. sildenOS never writes to it, so nothing on it can be damaged.
- **The drives inside this PC.** `drives` lists them, `drives add 1` makes the first one a folder in `/drives`, also after the next start, and `drives remove 1` takes it away again. NTFS is only read; FAT32 and exFAT can be written too.
- **Steam finds the games on your Windows drive.** Add the drive, and its Steam library shows up in Steam from its next start on. The drive is only read: what Steam and the games change goes to the disk of sildenOS. Tried with a drive made for the test, not yet with a real library.
- **Pulling out an exFAT drive while something was written to it could crash sildenOS.** It no longer does.
- If you have Steam, `update` fetches its newer files as well (about 310 MB). Games and your sign-in stay.

## 1.93
- **Steam.** `steam install` fetches the Linux it runs in (about 310 MB, checksum compared), then `steam` opens it. Steam itself (about 500 MB) comes from Valve at the first start. Windows games run through Valve's Proton. Tried with Bloons TD 6 on a Yoga 6. It needs an AMD processor.
- **The processor draws the games, not the graphics chip yet.** So this is for light games. A lower resolution in the game helps.
- **A game gets the entire screen**, without bars and frames, and gives it back when it ends. Start+F switches between that and your windows. F1 to F12 go to the game.
- **Ctrl+Q or Start+Q ends the game, and Steam stays open.** The game is asked first, so that it can save. If it hangs, the same keys once more end it at once.
- **Steam goes on out of sight**, for example while it downloads. `steam close` ends it, `steam remove` deletes it, and asks before it deletes your games.

## 1.92
- **Wi-Fi 6, and downloads many times as fast.** The driver for MediaTek cards now speaks 802.11ax and ac, uses channels of up to 80 MHz, and sends and takes many packets at once (block ack). Before, it was 802.11n on 20 MHz, one packet at a time. On a Yoga 6 a download went from about 14 to between 85 and 121 Mbit/s, which was all that the internet line gave.
- **When an access point does not get along with the newest standard, the next older one is tried by itself**, also when it joins but nothing gets through. `wifi standard ax`, `ac`, `n` or `old` says what is the newest to use.
- **`wifi` shows the standard, the speed of the link and lost packets.**
- **A command `steam` is there, but Steam is not part of a release yet.** It needs files that are still being made.

## 1.91
- **Several monitors at a docking station.** On laptops with AMD Ryzen 4000 to 7030, sildenOS lights up to three monitors behind one cable, before the login page or when they are plugged in. An ultrawide one gets its full 3840x1080. Tried on a Yoga 6 with an HP USB-C Dock G5.
- **Every screen can stand where you want it**: left, right, above or below any other. Drag them in the window (Start+Shift+M), or type `monitor 3 right of 2`. It is remembered for each monitor, so home and work can differ.
- **The pointer, Start+Tab and Start+O go through all of the screens.** `monitor only` keeps several monitors beside each other, with the laptop dark.
- **The monitor is lit before the login page again.** Since the PC starts faster, it waited until after the login.
- **The picture turns by itself when a Yoga 6 is folded into a tent, and back.** Its motion sensor sits in the keyboard controller, where sildenOS had not looked. `monitor turn report` shows what it felt lately, also the angle of the lid.

## 1.90
- **git, gcc, Python and more, straight on sildenOS.** `tools install` fetches them once (58 MB, checksum compared). Then `git clone`, `gcc`, `g++`, `make`, `python3`, `ssh` and others are commands like any other. They run directly on sildenOS, without a virtual machine, and see `/home`, nothing else.
- **sildenOS can build itself.** `git clone` the source into `/home/projects`, then `run build.sh`: on STDfs the kernel, the boot manager and the ISO took about 20 seconds in a virtual PC. `update file` installs what you have built.
- **`claude connect` finds these tools too**, so Claude Code can use git and a compiler on your PC.
- **`run` starts scripts for Linux as well**, by their first line (`#!/bin/bash`). Before, it read them as C.
- **Programs for Linux get the right answer when a folder is missing.** They were told that the disk is read-only, and git gave up.
- **The log keeps its lines apart** when two processor cores write to the serial port at the same time.

## 1.89
- **`claude connect`: a PC with sildenOS can be used from claude.ai/code.** It fetches Claude Code, Anthropic's own program, compares its checksum, asks you to sign in, and offers the folder `/home/projects`. The program runs directly on sildenOS, without a virtual machine. It sees `/home` and the Linux tools of the image, not the rest of sildenOS. There is no git in the image yet, and its full-screen view does not work in the terminal yet. Signing in with a real account and a connected session could not be tested before this release.
- **Ctrl+V pastes into a running program for Linux.** Before, the text landed unseen in the next command line.
- **`lx <command>` no longer crashes** now and then after another program for Linux had ended.

## 1.88
- **The fingerprint reader of the Yoga 6 opens the lock screen.** `fingerprint add` (or SETTINGS, User and lock) keeps a finger, up to five of them, `fingerprint test` shows how well they are known. After a start the password still comes first, and after five unknown fingers only the password works. What is kept is sealed with the PC's own key and never leaves it. The reader sees only 5 x 4 mm of skin, so now and then your finger needs a second touch.
- **Wi-Fi no longer gets lost when the PC is idle.** An access point forgets who says nothing for some minutes, and sildenOS did not notice. Now it gives a sign of life every 20 seconds and connects again when the router does not answer. After a lost connection it tries every minute at the latest; before, the pauses grew to ten minutes.

## 1.87
- **The time in Firefox is right from the start.** It could be an hour or more ahead, because many PCs keep the local time in their clock, and sildenOS took it for UTC. Now it compares with what web servers say over encrypted connections, and remembers it.
- **Pulling out a USB stick while something is written to it no longer freezes sildenOS for half a minute.** The PC's firmware kept asking the missing drive again and again; now the port is asked first. It takes five seconds at most. A stick in a hub is not covered yet.
- **`testlink`: moving the pointer reaches Firefox too**, not only clicks.

## 1.86
- **`testlink`: another PC can test this one.** For PCs that are only there to try sildenOS on. A computer on the same network can then type, point, look at the screen, read the log, copy files and install a build, so nobody has to take photos of error messages. It is off until you type `testlink on`, which shows a code; only who has the code gets an answer, only from your own network, and everything is encrypted. TEST LINK stands in the top bar as long as it is on. `testlink off` ends it.
- **`update file` installs a version from a file**, for builds of your own.

## 1.85
- **Videos in Firefox no longer drop pictures.** This is the real reason for the choppy videos, and what 1.84 said about it was at best a small part. Programs were told one time and woken by another: a wait until a certain moment took a whole second longer than asked. Firefox plans every picture of a video that way, woke up far too late, and threw the pictures away although the processor had nothing to do.
- **Firefox starts faster.** For every file it read, sildenOS took memory from the PC's firmware and gave it back, almost 4000 times during one start, and the firmware of some PCs is slow at that. Now it is asked a few times for a large piece. What is packed in the system image unpacks twice as fast, and on PCs with 8 GB or more it stays ready for the next start.
- **The second start is no longer busier than the first.** After a program for Linux had ended, everything that the next one waited for looked as if it had just happened, or a timer was forgotten and the program stood still.
- **Everything that needs a larger piece of memory for a moment is quicker**, not only Firefox: pictures, web pages, copying files.
- **Reading a file no longer waits for everything that is still to be written**, only for what concerns that file.
- **`browser report` shows how long the last start took**, step by step, and how much of it was the disk and the firmware.

## 1.84
- **The processor no longer dozes off during a video.** Each picture is a short piece of work with a pause after it, so the processor saw mostly pauses, slowed down, and pictures came late although there was hardly anything to do. While Firefox plays or keeps drawing there is now a lowest speed too. It ends a few seconds after the video, and heat still comes first.
- **Firefox's processor threads follow every change of speed.** Since 1.82 they kept the speed they had when Firefox was opened, also when the PC got warm.
- **`browser report` says how evenly the pictures come**, how long Firefox needs for one, how long it takes to the screen, and how fast its cores really work.

## 1.83
- **Firefox no longer stands still while files are saved.** Pages and pictures make Firefox save hundreds of small things, and all of it, sound and video included, waited for each one. These now go to the disk on the side, in the same order, and nobody waits. In the emulator a video that ran at less than half speed now runs at full speed, and pictures load faster.
- **Pages are answered faster**: the network is looked after the moment there is something to do, not every hundredth of a second.
- **Sound goes first.** What needs the processor only for a moment, such as sound, no longer stands in line behind heavy work. Up to 8 processor threads work for Firefox instead of 6.
- **`browser report` fits in one photo** and says what Firefox waited for since you looked last.
- Mended: when a program made for Linux lengthened a file on a FAT disk, the new part could hold old data from the disk instead of zeros.

## 1.82
- **Firefox runs in sildenOS itself, without Linux and without a virtual PC.** It is the genuine one from Mozilla, started like any other program: nothing has to start before it, closing and opening it again is quick, and it uses only the memory that it needs itself. It works on Intel processors too, and virtualization no longer has to be switched on in the firmware.
- **Your Firefox moves by itself.** Open it once after the update: bookmarks, passwords, sign-ins and settings come along, which takes about a minute the first time. The old copy stays until you type `browser tidy`. If something does not work, `browser how vm` brings the old way back.
- **Programs made for Linux can use the network**, use several processor threads at once, and ask the time without waiting. `lx curl` works, for example.
- **A file on STDfs can become shorter or longer without being written anew.** Some programs need that, and failed or left wrong contents before. Also mended: a damaged index made on purpose could have made sildenOS read outside its memory.
- The part that shows the windows of Linux programs went through millions of nonsensical messages. One mistake, with which a faulty program could have stopped sildenOS, was found and mended.

## 1.81
- **Programs made for Linux run in sildenOS itself, without Linux.** `run /home/program` starts one, with no virtual PC and nothing to wait for. The program runs directly on the processor, in a space of its own: it sees its own memory, `/home`, and the folders that Linux programs expect, and nothing else of the PC. This is the first part, for programs in the terminal. Windows, sound and the network come next, and then Firefox without its Linux.
- **`lx` opens a Linux shell**, and `lx <command>` runs one command, such as `lx sort`, `lx sed` or `lx sha256sum`. These come with Firefox's Linux (`firefox install`) and work on Intel processors too.
- **The USB stick is an installer and nothing else.** It opens a menu: install, upgrade, repair the start, remove a forgotten password, hardware, keyboard. Repair writes the boot manager again, puts sildenOS back in the firmware's list and lets you choose which snapshot starts. To try sildenOS it has to be installed, for example on a second drive.

## 1.80
- **The touch screen comes by itself when the firmware is busy with it at the start.** On the Yoga the firmware kept asking for it while it was being started, and then had it until the next restart. sildenOS now leaves the firmware less to trip over, and otherwise tries again after 4 seconds, then less and less often. `log touch:` says which try it was.
- **Text is no longer highlighted by itself.** Whoever had a finger on the touchpad just when sildenOS took it over from the firmware had a button that stayed pressed: every movement highlighted text. The same could happen with a touch screen that was taken for a mouse.

## 1.79
- **Smooth letters.** Text is drawn from an outline font, JetBrains Mono, at the exact size, also the large ones. `letters pixel` brings the old ones back, and `letters <font.ttf>` takes one of your own with letters of the same width.
- **Windows let the wallpaper through**, darker than behind the terminals, so that text stays easy to read. Frames are thin with round corners. The dark lines of an old screen are off; `scanlines on` switches them on. All of this is under Appearance in SETTINGS.
- **It is there sooner.** Firefox starts when you open it, no longer with the PC, whatever was chosen before; `browser boot on` gets it ready at every start again. The first screen waits half a second for a key instead of 1.2, and the splash screen goes as soon as the processor is calm.
- **Start+Space finds more**: every setting (Enter goes to its place), commands with what follows them, sums (`12*3.5`, Enter copies the answer), and the web when nothing else fits. Ctrl+Space no longer opens it, so programs can use that key.
- **Start+H shows all the keys**, as you have set them.
- A command with a typing mistake, or one from another system (`dir`, `kill`, `neofetch`), is answered with the one that was probably meant.
- Explanations in SETTINGS and the keys at the bottom of FILES are no longer cut off.
- `hardware` lists everything on USB, also when Bluetooth was found, and marks what may be a fingerprint reader.

## 1.78
- **Sound works from the start on a new installation.** Chips by Realtek, which most laptops have, were off until `sound on` had tried them out, because they once made loud noise. That was mended long ago. The volume is low to begin with, the check that the chip reads the right memory stays, and `sound off` still switches them off for good. Who had not switched them on so far hears them now too.
- **Touchpad and touch screen already start at the login**, also while a new user is made. Before, they waited until that was done.
- **The splash screen no longer waits for Wi-Fi.** It connects in the background while you log in. The splash screen still waits until Firefox is up and the processor has calmed down, so nothing stutters after the login.
- The log now says when they started and when the first touch came, and how things are when none comes for a minute: `log touch:`, and `log last touch:` for the start before.

## 1.77
- **STDfs, the Silden Technology Drive file system.** A new installation on a disk of more than 34 GB puts `/home` on it, on a partition of its own with the rest of the disk. So your files have all of it now; before, sildenOS used only the first 32 GB.
- **An installed system can move there: `stdfs setup`.** It uses the part of the disk that no partition has, asks first, copies `/home`, compares every byte, and keeps the old folder until you say `stdfs tidy`. Nothing else on the disk is touched. Without it all stays as it was.
- What it does that FAT32 cannot: a power cut leaves the state of a second ago, never half of one; every block has a sum, so damage is noticed instead of handed on; files may be larger than 4 GB; large folders stay fast.
- `stdfs` shows how it is, `stdfs check` reads and checks everything, `stdfs speed` measures it next to FAT32.
- The part that the PC starts from (`/system`, `/src`, Linux for Firefox) stays on FAT32: the PC's firmware can read nothing else.
- STDfs is new. It went through thousands of made-up power cuts and damaged disks, but not yet through years on real ones: keep a copy of what you cannot lose somewhere else. If you go back to a version before 1.77, `/home` there says where your files are.

## 1.76
- **Bluetooth headphones and speakers.** They are found like keyboards and mice: Start+K, LOOK FOR DEVICES, PAIR. All sound goes to them while they are connected: Firefox, the jingle, notifications. This also works on a PC whose own sound chip does nothing.
- They are called when sildenOS starts, and after they were out of reach for a moment. Otherwise choose them in the window, or `bluetooth connect`. Many come by themselves when they are switched on.
- They have a volume of their own, which starts low. When they go while something plays in Firefox, the sound is switched off rather than being loud in the room; the mute key turns it on.
- Not yet: the headphones' microphone and their buttons, and AAC. The sound goes over in SBC, which all of them know. Made with the AirPods Max in mind; not tried on real headphones yet.

## 1.75
- **USB drives open by themselves.** Plug one in and it is a folder in `/usb`, called as the drive is; a click on the message opens it. FAT32 and exFAT, for reading and writing; SD cards in a reader too. **`eject`** before you pull it out, or Eject in the menu of FILES. `drives` lists them. Drives with NTFS or ext4 are named, but cannot be read. Not tried on a real PC yet.
- **Zip files.** FILES shows what is in one, and Enter unpacks it into a folder with its name. `zip <folder>`, `unzip <file.zip>` and `unzip -l` do it in the terminal. Zip files with a password cannot be opened.
- **The right mouse button opens a menu in FILES**: open, copy, cut, paste, rename, delete, pack, unpack, new folder, eject. A finger that rests does the same, and the M key.
- **Long work goes on in the background**: packing, unpacking, and copying to and from drives. The bottom line says how far it is; Esc in FILES or `jobs stop` ends it, and nothing half done is left.
- **Start+Enter always opens one more terminal**, also when another window has the keys. Start+D goes back to one that is open.
- Files in FILES are renamed instead of copied and deleted, so that is quick for large ones too.

## 1.74
- **Every window is a tile.** Programs, files, the editor and Firefox open beside the terminals and make room for each other, instead of taking a workspace each. The window with the bright frame has the keys; a click or **Start+arrows** choose another one.
- **Start+Shift+arrows** move the window: it changes places with the one beside it. **Start and the left mouse button** drag it there, **Start and the right button** make it larger or smaller. That works over Firefox too.
- **Nine workspaces.** **Start+1** to **9** go to one, **Start+Shift+1** to **9** send the window there, and **Start+Ctrl+Shift+arrows** go to the next one or the one before (this was Start+Shift+arrows). Three fingers to the side still do the same. The numbers in the top bar show which are in use; a click goes there.
- **Start+F** gives one window the whole screen, and back. `windows` lists what is where.
- When a workspace is full, the next window opens on another one. After sleep everything is back in its place, in its size.
- Firefox follows the size of its tile; its picture is dark for a moment then. FILES shows what is in a file below the list when its tile is narrow. With two screens, a window can be dragged from one to the other.
- **Zooming in Firefox with two fingers works again and again.** After the first time, the key that means zoom stayed down in there: scrolling zoomed the page, and the next pinch did little or the wrong thing.
- In `/home/config/sildenOS.conf` the names `left terminal` and so on are now `left window`; the old ones still work.

## 1.73
- **Desktop PCs.** sildenOS notices that it runs on one: two monitors stand beside each other from the first start, the larger one is the main screen, and they go by their own names. Made with a Gigabyte B650E EAGLE WIFI6E, a Ryzen 7 9800X3D and a GeForce RTX 5080 in mind; not tried on them yet.
- **Sizes and refresh rates are read from the monitor**, also from the newer parts of its description, where wide and fast monitors keep theirs. Each screen starts with the largest size that the monitor is made for and the graphics card's firmware offers.
- **The window SCREENS has a line for each screen**, to choose its size, and its refresh rate where sildenOS drives the monitor itself (USB-C on laptops with AMD Ryzen 4000 to 7030). What is chosen goes back after 12 seconds unless you keep it. `monitor size` does the same, and lists what the monitor can do.
- On other graphics cards the firmware sets the rate, and there is no way to ask it for another one. sildenOS shows the rate that it measures, on AMD and NVIDIA cards that let it, and the fastest that the monitor lists.
- **Wi-Fi and Bluetooth with the MediaTek MT7902**, which sits on that Gigabyte board. New, and not tried on a real card yet.
- **Temperatures and fans of a desktop**: the sensor chip on Gigabyte boards (IT8689E) and the graphics card's own sensor, in `temp`, `fan` and `hardware`. The fans follow the curves of the firmware setup. When the processor reaches 82 °C, or with `fan max`, all of them are asked for full speed, and get their curves back afterwards. sildenOS never slows a fan down. It warns when the graphics card is at 92 °C.
- The limits for the processor fit a desktop's larger cooler: about 75 °C with `power auto`, 65 with `quiet`, 88 with `full`.

## 1.72
- **Gestures on the touchpads of ThinkPads**, such as the T14 of 2020: two fingers scroll and zoom, three change the workspace, taps click. Synaptics touchpads on the PS/2 port were only a simple mouse so far.
- **The middle button of the TrackPoint scrolls**: hold it and push the red point up or down, also in Firefox. The pointer stands still meanwhile. Pressed and let go without moving, it is a middle click. Mice at the PS/2 port do the same.
- Touchpads on the PS/2 port are read as fast as they send, by another thread of the processor. Until now they lagged behind, and keys had to wait for them.
- **Firefox does not wait for a core that sleeps too long.** In some PCs the timer of a sleeping core may come late; now the main core looks after them.
- `keyboard`, `hardware` and `browser report` show how long the last keys took on their way to Firefox: how long, not which ones.

## 1.71
- **A dock can be unplugged and plugged in again.** Many have a network port, and sildenOS held on to it when the dock was gone; the firmware then stopped the PC when the dock came back. Now it lets go at once, and the Wi-Fi takes over.
- **"The same" in the window SCREENS** no longer ends with an error and half a picture. sildenOS does not let the firmware change the laptop's resolution any more while a monitor is on that the firmware does not know; the picture is made larger or smaller for the monitor instead. The laptop's resolution can be changed while no monitor is on.
- After an error in a window the whole screen is drawn again.

## 1.70
- **A monitor at USB-C comes on by itself**, on laptops with AMD Ryzen 4000 to 7030: at the start, before the login page, and whenever one is plugged in. No more `monitor find`. When it is unplugged, everything moves to the laptop. `monitor auto off`, or SETTINGS, Screens, switches this off.
- **The arrangement is remembered**: beside each other or the same picture, on which side, and which is the main screen, also when the monitor was gone in between. It can be chosen while no monitor is there: `monitor beside left`.
- **A crash while a monitor was drawn no longer stops the PC.** A place in the picture that cannot be written to is left out, and `log drawing` shows what it was. A page for a crash now names the address as well.
- Should the PC stop while a monitor is switched on, the next start leaves it dark instead of stopping again.
- `monitor find` no longer claims that no picture arrives. Docks do not tell, though the monitor behind them shows one.

## 1.69
- **Tab completes words in the editor.** It knows the words around the cursor, those of the language, those of the other open files, and what sildenOS offers programs: `Screen.` and Tab lists all that `Screen` can do in Wren, `silden.` the functions for Python, JavaScript and Lua. One that fits is written at once. Several come in a small list: arrows choose, Tab or Enter writes it, more letters make it shorter, Esc closes it.
- After that, at the start of a line and after a space, **Tab makes spaces as before**. Marked lines still move to the right.

## 1.68
- **The folder with what sildenOS needs is called `/system` now**, not `/silden`: drivers' firmware, snapshots, Linux, settings that you do not write yourself. It is renamed when the new version starts, with all that is in it. Go back to an older version, and the boot manager gives the folder the name that one knows. Programs that still say `/silden/...` find their files.
- The small built-in browser is written **sildenWEB**.

## 1.67
- **The picture turns by itself also when the hinge says nothing useful.** Some Yogas always answer "laptop", however they are folded. Then the sensor in the processor decides now, going by how the laptop stood at the start.
- `monitor turn report` shows what the hinge and the sensor said during the last changes: fold the laptop, unfold it, and type it.
- **A monitor at USB-C that stayed dark** although `monitor find` lit the line to it: the firmware's program for the transmitter took the picture off the line again, and sildenOS puts it back now. `monitor find` also asks the monitor whether a picture arrives, and says so.
- **Ctrl no longer hangs in Firefox.** A key that was let go while a window of sildenOS was in front, or while Linux had much to do, stayed down in there; the same for zooming with two fingers.

## 1.66
- **Write programs in Python, JavaScript, Lua, C or Wren.** They run in sildenOS itself, not in the Linux for Firefox. `run file.py` starts one, Ctrl+R in the editor too; an error says where it is, and `fix` goes there.
- **`python`, `javascript` and `lua`** take one line after the other.
- **The same functions in every language**, in the module `silden`: text and pictures on the screen, keys, files, the web, sound, the clipboard, commands. `languages functions` lists them.
- **`programs new Weather python`** makes a program to begin with (also `javascript`, `lua`, `c`). A folder with a `main.py`, `main.js`, `main.lua` or `main.c` is a program now, and a single file in `/home/programs/built-in` a command.
- New small ones to look at and change: `snake` (Python), `life` (JavaScript), `stars` (Lua).
- Python is MicroPython 1.26: the language and the most used modules are there, packages from PyPI mostly are not. C++, Rust, Go and Java need compilers that are far too large for this; the editor has their colors.

## 1.65
- **One file for everything: `/home/config/sildenOS.conf`.** `config` opens it. It lists all that can be changed, as notes: take the # away in front of a line, change it, press Ctrl+S, and it counts. It stays when sildenOS is updated or a snapshot is taken back.
- **Your own keys.** Every key that works everywhere can be another one, several, or none (`search = Start+J`), and so can those of the editor. `Start+X = matrix` gives a key to any command. `config keys` shows what is in force; the hints at the bottom right follow it.
- **All settings, by name**, under the same groups as in SETTINGS: theme, wallpaper, text size, pointer speed, sound, Wi-Fi and the rest. When you change one in SETTINGS, with a command or a key, its line in the file changes too.
- **Themes of your own** (`[theme mine]`, based on another one), and **commands that run when the PC has started** (`[start]`).
- What is wrong in the file is said with its line, and everything else in it still counts. `config check` lists it, `config new` makes the file again and keeps the old one.

## 1.64
- **The windows and SETTINGS are written in Wren now**, in `/src/live`: `menus.wren` (the menus of the top bar and the power window), `settings.wren` (SYSTEM, SETTINGS, quick settings, the screens), `calendar.wren`, `search.wren` and `bluetooth.wren`. Open one in the editor, change it and press Ctrl+S: it counts at once, without building anything. If there is a mistake in it, the version that worked goes on.
- **Your own windows.** `Windows.add("name", object)` makes one, with `open`, `draw` and `key`. New for every Wren program: `Window`, `Input` (a line to type in), `Day` (dates), `Setting`, `Screens`, `Bluetooth`, `Search`, `Notes`, `Timer.after`. The manual has an example.
- What stays in C: drivers, the login page, the installer, the editor, and a plain interface for when a live file is broken. In safe mode the windows are not there; every setting has its command.

## 1.63
- **Draw on the screen: Start+Shift+D.** Pen, line, arrow, box and marker in eight colors, with the pointer or a finger. Ctrl+Z takes one back, Delete all of them. Start+Shift+S takes a part of the picture with the drawings on it, Start+S the whole screen, and then they are gone. Esc puts them away without a picture. Also `draw`.
- **Screenshots go on the clipboard too, and Firefox shares it.** Take one and press Ctrl+V in a page. The other way round, a picture copied in Firefox is saved with V in FILES. C on a PNG in FILES copies the picture as well.
- **The picture turns by itself** when the laptop is folded into a tent or a tablet, and back again. It asks the sensor in the AMD processor and Lenovo's hinge. SETTINGS, Screens, "Turns by itself" switches it off; Start+T still turns it by hand.
- **Three fingers to the side on the touch screen** change the workspace after a shorter way, and also when one of them is lost for a moment. This needs sildenOS' own driver for the touch screen.
- The touch screen gets more time to describe itself when it starts. If it does not start, `hardware` now says why, and it shows what the sensor and the hinge say.

## 1.62
- **Two screens beside each other.** With a monitor plugged in, each screen shows a workspace of its own: Firefox on the monitor and the terminals on the laptop, for example. The pointer goes over the edge from one to the other and takes the keys with it; a finger on the laptop's screen brings them there.
- **A window to arrange them: Start+Shift+M**, or `monitor window`. Drag a screen to where it stands (left, right, above, below), choose the main one, the same picture on both, or only one of the two. If you don't press KEEP IT within 12 seconds, everything goes back by itself, so a dark screen is no problem.
- **SETTINGS has a group Screens** with the same picture, the resolution and turning the picture upside down. Start+Space finds it too.
- Start+Tab goes to the other screen, Start+O changes the workspaces of the two over. Start+M now goes: beside each other, only the monitor, only the laptop, the same on both.
- All of it stays after a restart. When the PC is locked, only the main screen shows the login; the other one is dark.

## 1.61
- **Bluetooth: sildenOS has its own driver for the USB controller of the chip.** The Yoga 6's firmware leaves the three devices inside the laptop out and refuses to give them a number. sildenOS now takes such a controller over, asks the devices itself, and gives it back when the chip is not there.
- A controller with something plugged in is left alone, since that would stop working. sildenOS then asks you to unplug it and look again. While Bluetooth is on, that controller's USB ports only serve Bluetooth; "off" gives them back.
- Fixed: `bluetooth report` crashed on the Yoga 6, and the PC stood still while the ports were tried.

## 1.60
- **Bluetooth: an empty answer is no longer believed.** The Yoga 6's firmware says "done" when a device without a number is asked, and hands over only zeros. sildenOS took that for another device and stopped before its new ways; it also chose a wrong packet size from it.
- `bluetooth report` also shows what the USB controllers have written down themselves: which devices they know, and how the last commands ended.

## 1.59
- **Bluetooth: another way to start the chip.** On the Yoga 6 the firmware refused to give a number to a device that had been asked something first. Now the number comes first; if that fails too, the chip is used without one.
- `bluetooth report` is shorter, and says what each device at an inner USB port is.

## 1.58
- **Bluetooth: looks harder for the chip.** Some laptops leave it unstarted at an inner USB port. sildenOS now tries such a port three times: as before, with more time, and after its power was cut for a moment.
- Searching once more after "no Bluetooth chip found" really tries again; until now it skipped a port that had failed.
- `bluetooth report` shows every USB controller, what is at its ports, and why a port did not start.

## 1.57
- **Bluetooth has its sign in the top bar, and a window.** Click on it, or press Start+K: on and off, what is paired, and "look for devices" for new keyboards and mice. Choose one with the mouse, a finger or the keys; the number to type on a new keyboard is shown large. Del forgets a device.
- The sign is dark while Bluetooth rests, bright when something is connected. Closing the window does not stop a pairing: a notification says how it ended.
- Bluetooth is also in SETTINGS, quick settings and the search. A device that has forgotten this PC now says so in a notification.

## 1.56
- **Keyboards and mice on Bluetooth.** `bluetooth add` looks for those that are in pairing mode, a digit chooses one, and for a keyboard you type the number shown. From then on it comes back by itself, also after a restart. The older kind works, and Low Energy.
- It is made for the MediaTek MT7921 in the Yoga 6, whose firmware leaves the chip switched off: sildenOS starts its USB port and loads its program itself. Ordinary Bluetooth sticks that need no program of their own should work too. So far tried with a pretend chip only: `bluetooth report` says what it finds.
- Only what is paired gets in, and nothing counts as a key before the line is encrypted. The chip is only started when something is paired.

## 1.55
- **sildenOS lights a monitor at USB-C itself** (AMD Ryzen 4000 to 7030), when the firmware shows its picture on the laptop only: `monitor find`. It sets up the line to the dock, a second picture and the monitor's resolution, Full HD at 60 pictures a second at most for now. The laptop's screen stays as it is meanwhile. New, and so far only tried against a pretend chip: it says what happened at every step.
- When that does not work, `monitor find` offers the firmware's way, now cleaner and in half a minute at most.

## 1.54
- **`monitor find` tries harder** for a monitor at a USB-C dock (AMD Ryzen 4000 to 7030): it wakes the dock, starts the firmware's graphics driver again, and when that lights only the laptop, asks it for every other connector by name. It says what came of each try.
- `hardware` shows the ports of the USB controllers, also those inside the laptop that the firmware leaves out (that is where Bluetooth is), and which touch devices ACPI has.

## 1.53
- **The screen can be turned upside down**, for standing the laptop up like a tent or using it folded: Start+T, `monitor turn`, or a finger in quick settings. Touch turns with it.
- **`hardware` no longer crashes** on PCs whose firmware is careless with its list of USB devices. That list is there to find the Bluetooth chip.
- **A crash leaves traces.** It says in which part it happened and what called it, the log is saved all the time and not only in the first three minutes, and the next start tells you when the last one did not end properly: `log crash`.

## 1.52
- **`monitor report` talks to a dock.** When something is plugged in at USB-C but stays dark, sildenOS asks it over DisplayPort's side channel: which dock it is, how fast the line may be, and which monitor is behind it. The second step to monitors at USB-C.

## 1.51
- **Installing Firefox no longer freezes the system.** The disk was the reason: every small file that sildenOS wrote made the disk finish everything first, a dozen times over, and all of the PC waited for it. What Linux stores now goes straight to its place on the disk, in larger pieces, and the disk gets a rest in between.
- **Far less work after the start.** The log of the start was written anew every two seconds in the first three minutes. Now it only adds to its place on the disk, and settings that have not changed are not written at all.
- **Waiting costs nothing.** While it connects to Wi-Fi or waits for the network, the main core sleeps instead of asking again and again. And Linux gets its memory in small helpings, so nothing stands still while Firefox starts.
- **FILES shows pictures**: PNG, JPEG, WebP, BMP, GIF and SVG appear as they are, with their size, instead of as numbers. Enter opens them in sildenWEB.
- **Nine new themes**: `vaporwave`, `miami`, `neon`, `aurora`, `sixtyfour`, `blueprint`, `noir`, `sakura` and `pocket`; and `synthwave` glows more. F12 goes through them, or `theme vaporwave`. The wallpapers take their colors.
- **The top bar has a thin line between its parts**, with the same space around each. What a PC does not have leaves no hole.
- `monitor report` shows what the graphics chip knows about its connectors: which one has something plugged in, and where a picture goes. The first step to monitors at USB-C.
- `hardware` lists everything at the USB ports when it finds no Bluetooth, to find out which chip a PC has.

## 1.50
- **The first start-up jingle is back**, in place of the one from 1.49.

## 1.49
- **A new start-up jingle**: strings that swell, a tune that climbs, a fill on the drums and bells of glass, 4.4 seconds from a synthesizer of the eighties. `sound jingle` plays it, `sound jingle on` plays it at every start.

## 1.48
- **Wi-Fi is used again when a network port has nothing to offer.** With a dock, a monitor or an adapter plugged in, sildenOS took its network port and stayed with it, even with no cable in it: the top bar said CABLE and there was no network, although the Wi-Fi was connected. Now the Wi-Fi takes over when there is no address after 6 seconds, or the cable is pulled. A cable that works still comes first.
- The top bar says CABLE only when the cable is in use. `net` says which port was left out.
- `browser report` no longer shows a sleeping core as 100% busy.

## 1.47
- **The likely reason for the loud noise: the sound chip read the wrong memory.** Newer laptops guard the PC's memory: a device only gets at what the firmware has given to it. sildenOS' sound driver just took some, so the chip played rubbish, in place of the sound and even of silence. It asks the firmware now, as the Wi-Fi driver always has.
- **A lock**: before anything can be heard, the chip has to show that it reads and writes the right memory. If not, the speakers are never switched on.
- **`sound on`** tries it out carefully: a quarter of a second of silence, then a quiet tone as short, and it asks each time. Sound stays off unless both were right.
- `sound facts` shows every sound controller, not only the one for HDMI. `lag` also says how long the splash screen waited, and for what.

## 1.46
- **Sound chips by Realtek stay off for now.** On a Yoga 6 they made loud noise even when sildenOS played nothing but silence, and that can harm the speakers. Nothing is sent to them, whatever plays; videos go on without sound.
- `sound facts` reads how the chip is set up, without playing or changing anything. A photo of it helps to find the reason.

## 1.45
- **`sound fix`**: noise, or no sound at all? It plays silence and a tone in five ways, one after the other, and asks what you hear. The first one that is clean stays, also after a restart. If none is, a photo of what it shows at the end says a lot about the sound chip.
- **The loud crackling**: photos from a Yoga 6 say that everything up to the sound chip is right, so the noise comes from behind it. Chips like Realtek's ALC257 amplify a hidden input into the speakers after a reset, past volume and mute. sildenOS sets them up as completely as Linux does now, waits until they are awake, and looks again whenever something begins to play. Microphones and other unused connectors are off.
- `sound test chip` is equally loud at every volume. `sound facts` shows how the chip is set up.
- **The login page comes when the PC is ready for you**: the splash screen stays until Wi-Fi is connected, Firefox is up and the processor has calmed down. Any key ends the waiting, and it never takes longer than half a minute.
- Wi-Fi that is not found at the first try is tried again after 2 seconds, not after 20.

## 1.44
- **Crackling, videos that stop, and a slow PC while a video plays: a mistake in sildenOS that no test could show until now.** Every processor core has a clock of its own, and sildenOS compared times from different cores as if they were one clock. If one is behind by next to nothing, the sound jumps far ahead: the sound chip then plays leftovers, and the video, which follows the sound, runs wrong too.
- The clocks are measured now when the cores start, and what they differ is put right, for Linux behind Firefox as well. In an emulator with clocks 0.1 ms apart, a YouTube-like video had 62 holes in its sound and ran at half speed; now it has none and runs at full speed.
- The speed of the clock is measured more carefully: a firmware that was busy at that moment made it wrong.
- `browser report` and `lag` say how far apart the clocks are.

## 1.43
- **USB on laptops that start fast**: the Yoga 6 leaves its USB ports asleep at the start, so no keyboard or mouse was found there. sildenOS wakes them now, behind the splash screen. `keyboard` shows how many devices there are.
- If waking them ever stops the PC, the next start leaves them alone; `keyboard usb own` tries again.
- **Less work after the start**: what Firefox reads from the disk while it starts no longer goes through the firmware, which looked for every piece from the beginning of the file while everything else waited. In the emulator that took 6 seconds of the main core, now less than 1.
- `lag` shows what kept the PC busy in the first two minutes after the start.

## 1.42
- **Keyboards and mice on USB**, at USB-A and USB-C, also behind a hub or a dock, plugged in at any time. sildenOS reads them itself now: every key of the layout, the Start key, keys that are held, the wheel. Before, the PC's firmware did, with American keys only and often without mice.
- `keyboard` lists them. If one makes trouble: `keyboard usb firmware` gives them back.
- **A monitor at USB-C or HDMI**: the same picture on both, also when their sizes differ, or only on the monitor, in its own full size. **Start+M** takes the next choice; also `monitor` and SETTINGS, Appearance.
- Have the monitor plugged in when the PC starts: then the firmware finds it. For one plugged in later, try `monitor find`. It starts the firmware's graphics driver again, and the PC restarts by itself if the picture does not come back.
- Tried in an emulator only, not on a laptop yet. A second desktop on the monitor, beside the first, is not possible yet, and neither is Bluetooth.

## 1.41
- **The crackling and the loud noise: a mistake in sildenOS, there since 1.36, is most likely the reason.** It asked the sound chip where it was, and wiped what had been heard right up to that place. When a chip says that a little too early, it fetches the wiped parts instead of the sound, thousands of times a second. Now nothing near that place is touched, and sildenOS' own clock says where it is.
- **Videos that stop after a picture or two** probably come from the same place: a few wrong answers from the chip made the sound jump ahead by more than a second, and a video follows its sound. With a pretended chip that counts like that, 1.40 spoils all of a plain tone, and 1.41 nothing.
- Keep the volume low for the first try all the same: this is not tested on a laptop yet. `sound test chip` plays one tone from the chip alone, and says how it counts.
- **Zooming in Firefox** with two fingers, on the touchpad and on the screen, smoothly and around the place where the fingers are.
- **Three fingers to the side** go to the next workspace or the one before, on the touchpad and on the screen.
- **The palm of your hand** on the touchpad does nothing now: not while you type (in Firefox too, where sildenOS did not notice typing before), not at the edges, and not when the touchpad itself says that it is no finger. Pressing the pad down always clicks.
- The Linux behind Firefox is new, so `update` fetches about 110 MB this once.

## 1.40
- **sildenOS stays quick while a video plays.** A warm laptop slows down its processor cores, and until now that included the one core that the keys, the pointer, the screen and the sound wait for. That one keeps its speed now.
- **The sound of Firefox no longer depends on that core.** Linux' own cores keep the sound chip supplied too, there is twice as much in reserve, and what makes sound goes first when a film keeps everything busy. In a test that stops the main core for 0.7 seconds, again and again, 1.39 had gaps and 1.40 has none.
- What Firefox writes to the disk is collected and written in order, a few milliseconds at a time. Before, the whole PC waited for each write.
- While Firefox plays something, the processor may reach 80 °C before it slows down (74 before), and it is not slowed down as far.
- YouTube sends its videos as VP9 instead of AV1 now, which is less work for a processor. `about:config`, `media.av1.enabled` changes it back.
- `browser report` also shows what kept sildenOS waiting in the last minute, gaps in the sound, the temperature and the speed limit. If a video still stutters, a photo of it helps most.
- These changes are tested in the emulator only, not on a laptop with its own sound chip. Is the sound harsh? Then try `sound test` without Firefox: that tells whether it is the chip or Firefox.
- The Linux behind Firefox is new, so `update` fetches about 110 MB this once.

## 1.39
- **A wallpaper is there from the start**: `sunset`. Start+Shift+W only changes it now, and yours stays after a restart. If you do not want one: `wallpaper off`, or SETTINGS, Appearance.
- Eight new wallpapers in the same style: `highway`, `city`, `peaks`, `ocean`, `pyramid`, `planet`, `tunnel` and `circuit`. Like the four before, they are drawn in the colors of the theme, so F12 changes them too.

## 1.38
- Sound: Realtek's chips are set up like Linux does it. Among other things, a hidden way from the input for beeps to the speakers is closed, on which noise could be heard.
- A wrong answer from the sound chip about where it is no longer spoils what is played, there is twice as much in reserve for Firefox, and a gap is a short silence and not a crack.
- **The volume is 25 at most after this update**, to be careful. Try `sound test` first. `sound` counts gaps and wrong answers.
- After one long delay Firefox could stay silent until the video was paused. Not any more.
- A jingle for the start, as from a synthesizer of the eighties. It is off until you want it: `sound jingle on`, or SETTINGS, Sound. `sound jingle` plays it once.
- HTOP is called SILDSCOPE now, and `sildscope` opens it.
- NETWORK_TOOL encrypts what it knows about your networks, with a key that only this PC has. What was there is encrypted at its next start. Before, it was plain text on the disk.
- The name is written sildenOS everywhere, also in the folder that Firefox sees. That is why `update` fetches about 110 MB this once.
- Videos in Firefox run more smoothly. Firefox draws exactly the pictures that are shown now, 60 a second at an even pace. Before, it drew as many as it could, and it was chance which of them reached the screen.
- While Firefox plays something, a warm processor no longer halves the number of pictures (only above 85 °C), and it may get 6 °C warmer before it slows down. `power quiet` stays as it was.
- `browser report` says how evenly the pictures came when you last looked at Firefox.

## 1.37
- Firefox has sound. It goes through sildenOS: the volume keys, VOL in the top bar and mute count for Firefox too, and music from `play` can be heard at the same time.
- Firefox finds a library for H.264 video and AAC sound now, the kind that most MP4 files and many pages use. This is not tried with a real Firefox yet.
- The Linux behind Firefox is new for this, so `update` fetches about 110 MB this once. Your Firefox and what is in it stay as they are.

## 1.36
- Sound: sildenOS has its own driver for HD Audio. `sound test` plays a tone on every connector, left and then right. It has only been tried in an emulator so far.
- `play <file>` plays MP3 and WAV files, also with Enter in FILES. The music goes on while you do something else.
- The volume: the keys on the laptop, VOL in the top bar, quick settings (Start+A), SETTINGS, Sound, and `volume`.
- Notifications make a short tone. `sound blips off` keeps them silent.
- `hardware` also says which Bluetooth chip there is, for the driver that comes later.
- Headphones that are plugged in make the speakers quiet.
- Firefox has no sound yet, that comes next. If the speakers of your laptop stay quiet, headphones may work: some speakers have an amplifier that needs a driver of its own.

## 1.35
- The editor (F3) keeps up to twelve files open, with their names in a row at the top. Ctrl+Tab goes to the next one, Ctrl+W closes one, and a click on a name does what you expect.
- Ctrl+B puts two or three files side by side. Alt+Left and Alt+Right, or a click, go from one to the other.
- Find (Ctrl+F) shows all places while you type and how many there are; the arrows go through them. Replace (Ctrl+H) asks for each one: yes, no, or all the rest.
- More colors for code, and for more kinds of files: C, Wren, JavaScript, Python, shell, HTML, CSS, JSON, Markdown and settings files. They follow the theme.
- Ctrl+Y does again what Ctrl+Z took back. Ctrl+/ makes lines a comment, Tab and Shift+Tab move marked lines in and out, Alt+Up and Alt+Down move them, Ctrl+D writes them twice.
- The bracket that belongs to the one at the cursor is shown, and so is the line with the cursor.
- All open files come back after sleep, also changes that were not saved.

## 1.34
- Quick settings: Start+A, or the new button beside the power button, opens one window with Wi-Fi, brightness, theme, wallpaper, text size, speed, fan, notifications and firewall. Lock, power, calendar and all settings are one click further.
- A calendar: Start+C, or the menu of the clock. A month with week numbers; N writes a reminder for the day that is chosen, D deletes one.
- Reminders come up in the corner when it is time, or after the next start if the PC was off. In the terminal: `remind 18:30 dinner`, `remind friday 9:00 every week meeting`, `remind in 10 minutes tea`. They are lines in /home/reminders.txt.
- Wallpaper behind the terminals: Start+Shift+W takes the next one. Four are drawn in the colors of the theme, and pictures in /home/pictures/wallpapers take part. They are darkened (or made pale, with a light theme) so that the text stays readable.
- A trash: what is deleted in /home or /src, in FILES or with `rm`, can be brought back for 30 days. Ctrl+Z in FILES does it at once, B shows the trash, and `trash` does the same in the terminal.
- To delete for good: Shift+Del in FILES, `rm -f`, or empty the trash. What Firefox deletes does not go through the trash.
- The brightness can be set where the PC's firmware offers it (`brightness 60`). Not tried on a real laptop yet; many leave it to the graphics driver, and then sildenOS says so.

## 1.33
- Notifications: a message in the upper right corner for some seconds, over anything, also Firefox. A finished download, a low battery, too much heat, a network that is gone or back, and a new version of sildenOS use them.
- A click on one opens what it is about; the cross closes it. The last ones are in the menu of the clock, where a dot shows that there is something new, and in the list of `notify`.
- `notify off`, or SETTINGS, Appearance, keeps them out of the corner. Warnings still come up.
- Pictures of the screen: Print Screen or Start+S takes all of it, Start+Shift+S or Shift+Print Screen a part that you draw a frame around. They are saved as PNG in /home/pictures, and `screenshot` does the same.
- First step towards sound: `hardware` shows the sound controller, its chip, what is connected to it and the speakers' amplifier. Nothing is played yet; a photo of it is what is needed to go on.

## 1.32
- The top bar has menus: right-click, click or tap on the network, the processor and memory, the heat, the battery, the clock or anywhere else on the bar.
- Network: Wi-Fi on and off, the networks that were heard, details of the connection, the firewall. The others: speed, fan, what closing the lid does, HTOP, themes, a new terminal and more.
- A power button at the right end of the bar opens a window in the middle of the screen: LOCK, SLEEP, RESTART and POWER OFF. Start+P opens it too, and Start+Space finds it.
- It asks again before it restarts or switches off with unsaved changes in the editor.

## 1.31
- SETTINGS in the SYSTEM tab: everything that can be changed while the PC runs, sorted in eight groups: appearance, mouse and touchpad, keyboard, power and cooling, network and updates, browser, user and lock, and which programs start with the PC.
- Arrow keys choose and change, or the mouse does. Changes work at once and are saved. A new screen resolution goes back by itself after 10 seconds unless you keep it.
- `settings` opens it, also at a group: `settings mouse`. Start+Space finds it too.
- The rest of the SYSTEM tab is an overview now: processor, heat, memory, disk, network and battery. The themes and resolutions moved to SETTINGS.

## 1.30
- First part of the support for the ThinkPad T14 Gen 1 (AMD): the fan. Its speed is shown, and when the processor gets hot it runs at full speed until it is cool again; `fan max` keeps it there.
- `hardware` shows on one page what a PC is made of and what sildenOS can use: model, processor, network and Wi-Fi card, touchpad, TrackPoint, fan. A photo of it is what is needed to add support for another laptop.
- Synaptics and Elan touchpads and TrackPoints on the keyboard controller are recognized by name. They work as a simple mouse for now.

## 1.29
- The slide to and from Firefox is smooth: most lines of Firefox's picture were mixed up while it moved. Linux also stands still for that moment, so it takes nothing away from the drawing.
- The slide starts less abruptly and takes 0.2 seconds, and the screen is not drawn once more at its end. `video` also shows the slowest picture of the last one.

## 1.28
- Start+Enter in Firefox or any other program leads back to the terminals. In the terminals it opens one more, as before.

## 1.27
- Start+Q puts Firefox away instead of ending it, and Start+B brings it back at once, with everything as it was. Put away, it keeps its memory but uses no processor time.
- A download that is going on when Firefox is put away comes to its end first (up to half an hour).
- When the PC runs short of memory, a Firefox that was put away is closed properly. `browser close`, or Ctrl+Q in Firefox, closes it at once.
- What Firefox and its Linux read from the disk is kept in memory, so a start needs far fewer reads, and starting again after closing hardly any.
- The splash screen no longer waits for Firefox: the desktop comes at once, and Firefox gets ready in the background.
- Start+Shift+arrows go from one workspace to the next: 1 the terminals, 2 Firefox, then everything else in the order you opened it. Start+Q takes it out of the row.
- The screen slides when the workspace changes, in 0.17 seconds. `video` shows how smooth it was.
- Ctrl+A in the terminal highlights the line you are typing: type to replace it, Backspace deletes it, Ctrl+C copies it, Ctrl+X cuts it. In the editor it highlights everything.
- Start+D leads back to the terminals, in place of Ctrl+D. Ctrl+D and Ctrl+Q belong to Firefox again.

## 1.26
- Start+Space (outside Firefox also Ctrl+Space) opens a search window in the middle of the screen. Type a part of a name, Enter opens it: programs, places like FILES, EDITOR or Firefox, and the files and folders in `/home` and `/src`.
- Text opens in the editor, folders in FILES, and web pages, pictures, PDF, music and film in Firefox. Several words can come in any order.
- The row of tabs at the top is gone, and what is open has that row more. F1, F2 ... still work; the search window shows them.
- With nothing typed, the window lists the programs and places. The mouse and a finger work as well: a tap on "Start+Space search" at the bottom right opens it.
- FILES and `web` open a file from `/home` in Firefox. Before, Firefox searched the internet for its name.

## 1.25
- The first tab is a desktop now: only terminals, as tiles. Start+Enter opens one more (up to nine, if the screen has room), Start+Q closes it. Start with the arrow keys, or a click, goes from one to another.
- Every terminal has its own text, folder and half-typed line. They come back after `sleep`. One command runs at a time: while one works, the other terminals wait.
- Ctrl+D leads back to the terminals from everywhere, also from Firefox.
- Start+B opens Firefox. Ctrl+Q or Start+Q closes it, in the background, and you are back at the terminals at once.
- Start+Q on a program's tab ends the program.
- Closing Firefox no longer makes the PC stand still while its memory is tidied up. The memory is kept for the next start, and given back when something else needs it.
- The top bar shows the network (the name of the Wi-Fi network and how strong its signal is, or CABLE), the processor and the memory, beside temperature, battery and time.
- LIVE_STATS is still beside the other tabs; the terminals use the whole width.

## 1.24
- No more lag after the start: starting the Wi-Fi card, listening for networks and joining one goes on in the background. Before, keys and the screen stood still for those seconds. The same when a lost connection comes back, and for `L` on the Wi-Fi page of NETWORK_TOOL.
- Firefox loading its files no longer holds up keys and the screen: they get their turn every few milliseconds.
- `htop`, `plist` and `cores` count a processor thread as busy only while Linux works on it. Before, every thread that Linux had counted as 100%, also when it slept, so Firefox always showed about 700%.
- A message that comes while you type in the terminal gets a line of its own, and the prompt comes back below it. Before, it disappeared at once.
- `log` has a line "slow: ..." for whatever kept the keys and the screen waiting for more than a tenth of a second.

## 1.23
- NETWORK_TOOL asks nobody anything before you press `R` (scan). One press is one scan; `V` scans again every minute until you press it again. It no longer starts with the PC: this update takes it off that list once.
- Text in NETWORK_TOOL goes on below instead of being cut off, on every page and in narrow windows.
- The chosen device is shown at the right, where LIVE_STATS is otherwise, on all pages of NETWORK_TOOL. The wheel over it scrolls it.
- TOPOLOGY: the arrow keys go to the next device in all four directions, a click chooses, a double click opens. It scrolls smoothly like a web page; so do the other lists. `Tab` goes to the next page.
- `pkill network_tool` stops a program (`kill` does the same). `pkill firefox` closes Firefox and its Linux.
- `plist` shows what is running: ID, kind, processor use, memory and time.
- `htop`, a new program, shows the same live: a meter for each thread, memory, disk, and a list to sort. `K` stops a program.
- Tab completes more in the terminal: programs, themes, snapshots, Wi-Fi networks, what can follow a command, and names with a space. With several possibilities they are listed; before, that list disappeared at once.
- PROGRAMS shows which programs start with the PC.
- For your own programs: `Screen.scrollTo`, `Tabs.add(name, tab, width)` with `Screen.panel`, `Sys.processes` and `Sys.threads`.

## 1.22
- NETWORK_TOOL says what each device is: "Sonos One S18 (speaker)", "iPhone", "Synology DS220+ (NAS)", and why it thinks so. It asks every device once a day: ports, UPnP, SNMP, and the title of its web page.
- TOPOLOGY and DEVICES show everything known about the chosen device beside the list: model, maker, system, firmware, ports, answer times, how long it was here. Enter fills the page with it, `I` looks closer.
- Give devices a room, a note and a kind of your own; find, sort, approve and watch them; `E` writes the list for a spreadsheet.
- A new page, TIMELINE (`T`): when each device was here, for a month back. `H` lists the keys of every page.
- HEALTH also notes when the internet was slow, and whether the fault was at home or outside.
- SECURITY finds ports that the router has opened to the internet, devices you have not approved, and name servers that do not check signatures. It shows what is new since the last time.
- 13 new tools, among them the router's own page of facts, SNMP, free addresses, who stays online, health check, me or them, fastest name server, what DNS blocks, who owns an address, game servers, and a report as a file.
- The firewall lets a program's `Net.get` reach any port of a device on your own network, for that one connection only. Web pages still cannot.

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
- `update` looks for a newer sildenOS on GitHub, says what is new, and installs it: no USB stick needed. It becomes the next snapshot, so `rollback` brings the old one back.
- The Linux behind Firefox is only fetched when it has changed.
- Once a day sildenOS looks by itself and says so when there is something new; it never installs by itself. `update notify off` stops that.
- What `update` did before, keeping your own changes in /src as a snapshot, is now called `build`.

## 1.17
- The touchpad starts also when the firmware keeps asking the touch screen without end (Lenovo Yoga 6).
- Firefox opens without its waiting screen, on which it got stuck.
- `browser report` shows what Firefox and its Linux are doing when something hangs.
