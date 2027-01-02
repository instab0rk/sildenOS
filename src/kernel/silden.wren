// The sildenOS API for Wren. Every live .wren file starts with something like:
//   import "silden" for Screen, Sys, Color
// Methods marked "foreign" are carried out by the system (see kernel/script.c).

// Theme colours. Always use these names, so themes can switch while things run.
class Color {
  static back { 0 }
  static node { 1 }
  static text { 2 }
  static sub { 3 }
  static line { 4 }
  static inet { 5 }
  static gw { 6 }
  static pc { 7 }
  static ok { 8 }
  static unk { 9 }
  static bad { 10 }
  static hi { 11 }
  static input { 12 }
  // a colour change inside printed text:  Term.print(Color.ink(Color.ok) + "done")
  static ink(c) { String.fromByte(1) + String.fromCodePoint(97 + c) }
}

// A rectangle in character cells.
class Rect {
  construct new(x, y, w, h) {
    _x = x
    _y = y
    _w = w
    _h = h
  }
  x { _x }
  y { _y }
  w { _w }
  h { _h }
  right { _x + _w }
  bottom { _y + _h }
  inner { Rect.new(_x + 1, _y + 1, _w - 2, _h - 2) }
  toString { "Rect(%(_x), %(_y), %(_w), %(_h))" }
}

// A key press. char is the typed character ("" for other keys); name is "up", "down", "left", "right",
// "home", "end", "insert", "delete", "pageup", "pagedown", "f1".."f12", "escape", "enter", "backspace", "tab" or "".
class Key {
  construct new_(ch, name, ctrl, alt, shift) {
    _ch = ch
    _name = name
    _ctrl = ctrl
    _alt = alt
    _shift = shift
  }
  char { _ch }
  name { _name }
  ctrl { _ctrl }
  alt { _alt }
  shift { _shift }
  isChar { _ch != "" }
  isMouse { _name == "click" || _name == "doubleclick" || _name == "rightclick" || _name == "wheelup" || _name == "wheeldown" || _name == "hold" }
  toString { (_ctrl ? "ctrl+" : "") + (_alt ? "alt+" : "") + (_shift ? "shift+" : "") + (_ch != "" ? _ch : _name) }
}

class Battery {
  construct new_(l) { _l = l }
  percent { _l[0] }
  charging { _l[1] }
  onMains { _l[2] }
  low { _l[3] }
  minutes { _l[4] }                                  // until empty, or until full while charging; -1 when not known
  // "87%", with an arrow up while charging and down on battery
  toString { "%(percent)\%" + (charging ? " ↑" : onMains ? "" : " ↓") }
}

class Time {
  construct new_(c) { _c = c }
  year { _c[0] }
  month { _c[1] }
  day { _c[2] }
  hour { _c[3] }
  minute { _c[4] }
  second { _c[5] }
  date { "%(year)-%(Text.two(month))-%(Text.two(day))" }
  clock { "%(Text.two(hour)):%(Text.two(minute)):%(Text.two(second))" }
  toString { date + " " + clock }
}

// Text helpers that count characters, not bytes (so æøå line up).
class Text {
  static cut(s, n) {
    s = "%(s)"
    return s.count <= n ? s : s.take(n.max(0)).join()
  }
  static tail(s, n) { s.count <= n ? s : s.skip(s.count - n).join() }
  static left(s, n) {
    s = cut(s, n)
    return s + " " * (n - s.count).max(0)
  }
  static right(s, n) {
    s = cut(s, n)
    return " " * (n - s.count).max(0) + s
  }
  static size(b) { b < 10240 ? "%(b) B" : (b < 10485760 ? "%((b / 1024).floor) KB" : "%((b / 1048576).floor) MB") }
  static two(n) { n < 10 ? "0%(n)" : "%(n)" }
  foreign static lower(s)                           // "ÆBLE" -> "æble"
  // broken into lines of at most  width  characters, at the spaces
  static wrap(s, width) {
    var out = []
    var line = ""
    for (word in s.split(" ")) {
      if (line != "" && line.count + 1 + word.count > width) {
        out.add(line)
        line = word
      } else {
        line = line == "" ? word : line + " " + word
      }
    }
    out.add(line)
    return out
  }
}

// Days as numbers, counted from 1970-01-01, so they can be added and compared.
class Day {
  static number(y, m, d) {
    if (m <= 2) y = y - 1
    var era = (y / 400).floor
    var yoe = y - era * 400
    var doy = ((153 * (m + (m > 2 ? -3 : 9)) + 2) / 5).floor + d - 1
    return era * 146097 + yoe * 365 + (yoe / 4).floor - (yoe / 100).floor + doy - 719468
  }
  // [year, month, day]
  static parts(n) {
    var z = n + 719468
    var era = (z / 146097).floor
    var doe = z - era * 146097
    var yoe = ((doe - (doe / 1460).floor + (doe / 36524).floor - (doe / 146096).floor) / 365).floor
    var doy = doe - (365 * yoe + (yoe / 4).floor - (yoe / 100).floor)
    var mp = ((5 * doy + 2) / 153).floor
    var m = mp < 10 ? mp + 3 : mp - 9
    return [yoe + era * 400 + (m <= 2 ? 1 : 0), m, doy - ((153 * mp + 2) / 5).floor + 1]
  }
  static weekday(n) { (n + 3) % 7 }                  // 0 is Monday
  static inMonth(y, m) { (m == 12 ? number(y + 1, 1, 1) : number(y, m + 1, 1)) - number(y, m, 1) }
  static week(n) {                                   // the number of the week, as in most of Europe
    var thursday = n - weekday(n) + 3
    return ((thursday - number(parts(thursday)[0], 1, 1)) / 7).floor + 1
  }
  static today {
    var t = Sys.time
    return number(t.year, t.month, t.day)
  }
  static names { ["Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday", "Sunday"] }
  static months { ["January", "February", "March", "April", "May", "June", "July", "August", "September", "October", "November", "December"] }
}

// Drawing goes into an off-screen grid; the system shows it after each key, or when you call flush().
class Screen {
  foreign static cols
  foreign static rows
  foreign static width
  foreign static height
  foreign static put(x, y, ch, fg, bg)
  foreign static text(x, y, fg, bg, s)              // returns the x after the text
  static text(x, y, fg, s) { text(x, y, fg, Color.back, s) }
  foreign static fill(x, y, w, h, ch, fg, bg)
  static fill(r, fg, bg) { fill(r.x, r.y, r.w, r.h, " ", fg, bg) }
  static clear(r) { fill(r.x, r.y, r.w, r.h, " ", Color.text, Color.back) }
  foreign static box(x, y, w, h, fg, bg, title)
  static box(r, fg, title) { box(r.x, r.y, r.w, r.h, fg, Color.back, title) }
  foreign static flush()
  foreign static redraw()
  foreign static later()                            // draw everything again as soon as this script is done
  foreign static scrollBegin(x, y, w, h, top, lines)  // what follows scrolls smoothly under fingers: line "top" of "lines" is the first one shown.
  foreign static scrollEnd()                          // Draw from the line above the area to the line below it, both included
  foreign static scrollTo(line)                       // glides there, by way of "wheelup" and "wheeldown"; false when it cannot: then go there at once
  foreign static pixels(x, y, w, h, list)           // raw pixels, 0xRRGGBB numbers
  foreign static picture(x, y, w, h, path, stamp)   // a picture file, as large as fits: gives its size as text, "" while it is still being read, null when it is
                                                    // not one that can be shown. stamp: any text that changes with the file
  foreign static icon(x, y, program)                 // "firefox", "steam" or "discord": its icon in two cells of the top bar; false when there is none
  foreign static isPicture(path)                    // by its name
  foreign static view_
  static view { Rect.new(view_[0], view_[1], view_[2], view_[3]) }   // where the active tab draws
  foreign static setView_(x, y, w, h)
  foreign static panel_
  static panel {                                     // the part at the right, for a tab added with a width for it; null when the screen is too narrow
    var p = panel_
    return p == null ? null : Rect.new(p[0], p[1], p[2], p[3])
  }
  static view=(r) { setView_(r.x, r.y, r.w, r.h) }
  foreign static hotspot(x, y, w, h, key)           // a click inside gives this key instead ("f2", "enter", "x"; "power", "network", "load", "heat", "battery", "clock", "quick", "bluetooth" and "bar" open the menus of the top bar); until the next redraw
}

class Sys {
  foreign static firefoxTab                          // true: the WEB tab is Firefox, false: sildenWEB
  foreign static version
  foreign static snapshot
  foreign static user                               // the name chosen at the first start
  foreign static theme
  foreign static keymap
  foreign static cpu
  foreign static cpus                                 // processor threads in the machine
  foreign static cpusBusy                             // how many did something in the last half second
  foreign static cores                                // how many can work at once (see Task)
  foreign static cpuUsage
  foreign static cpuHistory(n)
  foreign static memUsed
  foreign static memTotal
  foreign static diskTotal
  foreign static diskFree
  foreign static readonly
  foreign static dirty
  foreign static modules
  foreign static ticks                               // milliseconds since start
  foreign static cursorShown                         // draw text cursors now? solid while keys come in, then blinking
  foreign static touch                               // true when the last click, drag or scroll came from the touch screen
  foreign static clipboard                           // the copied text, "" when empty; Ctrl+V gives the tab the key "paste"
  foreign static copy(text)
  foreign static hasPicture                          // a picture is on the clipboard instead: a screenshot, or one that was copied in Firefox
  foreign static savePicture(path)                   // writes it to a file (PNG); true when that worked
  foreign static copyPicture(path)                   // puts a PNG file on the clipboard
  foreign static clipNumber                          // grows whenever something is copied
  foreign static dragX                               // with the key "drag": the cell where the button went down
  foreign static dragY
  foreign static scrollLines                         // with the keys "wheelup" and "wheeldown": how many lines to scroll
  foreign static mouseX                              // the mouse pointer's cell; keys "click", "doubleclick" (after a click), "rightclick", "wheelup", "wheeldown"
  foreign static mouseY
  foreign static mouse                               // true while the pointer is shown
  foreign static battery_
  static battery { battery_ == null ? null : Battery.new_(battery_) }   // null on a PC without a battery
  foreign static card                                // null, or [0 to 2: how hot, "GPU 45°C 30% 120W"] while an NVIDIA card is in use for Steam
  foreign static graphics                            // null without an NVIDIA card, or [name, °C, watts, percent at work, percent of the fan]; -1: not known
  foreign static claudeActive                        // Claude Code is at work: 1 for somebody at this PC, 2 from claude.ai/code, 3 both; 0 it is not
  foreign static bluetooth                           // 0 not in use, 1 on, 2 a device is connected; -1 not in this start
  foreign static apps                                // the larger programs for Linux that run: ["steam", true] and so on; false: without a window that one could see
  foreign static windows                             // all that are open: [[name, number for "windows go", screen from 0, workspace from 1, how: 0 on a workspace that is not shown, 1 behind another one, 2 to be seen, 3 in front on its screen, 4 it has the keys, x, y, w, h in thousandths of its screen, the higher the later it was used], ...]
  foreign static lightsState                         // the lights in the case (src/kernel/rgb.c, changed with the command lights): [-1 none, 0 fine, 1 the parts are being asked, 2 one is being measured; the chip, or why there is none]
  foreign static lights                              // [[name, effect, colour as "ff8800", speed 1 to 10, brightness in percent, LEDs (0 not known, -1 one colour for all), who knows it: 0 nobody, 1 the parts, 2 the user, [LEDs of each part]], ...]
  foreign static lightsTheme                         // they have the colour of the theme
  foreign static lightsKeyboard                      // how bright a keyboard with lights is, in percent; -1: there is none that sildenOS can colour
  foreign static lightsWalk                          // while measuring: [zone from 0, which LED]
  foreign static sharing                             // the screen that Discord sees (cast.c), from 1; 0: none
  foreign static listens                             // a microphone (mic.c): 0 off, 1 something listens, 2 something wants to and hears only silence
  foreign static testLink                            // 0 off, 1 another PC may use this one (testlink on), 2 it does so now
  foreign static volume                              // 0 to 100, -1 when it is muted; null without sound
  foreign static song                                // [name, second, seconds in all, paused]; null when nothing plays
  foreign static play(path)                          // an mp3 or wav file; gives a text that says how it went
  foreign static temperature                         // processor, degrees C; null without a sensor
  foreign static fanSpeed                            // turns per minute; null when not known
  foreign static processes_
  static processes { processes_.map {|p| Process.new_(p) }.toList }   // all that runs, see Process
  foreign static threads                              // a list of [core, percent] for each thread of the processor in use; the first is the main one
  foreign static installer                           // started from a USB stick or disc: only what installing needs runs
  foreign static network
  foreign static link                                // [0 offline, 1 connecting or 2 online, "WI-FI name" or "CABLE", signal in percent or -1]
  foreign static firewall                            // "on", "on, 3 blocked" or "OFF"
  foreign static args                                // for "run file.wren a b c"
  foreign static clock_
  static time { Time.new_(clock_) }
  foreign static status(color, text)
  foreign static log(text)                           // a line in the log of this start (the command  log )
  foreign static open(path)                          // a file or folder, with what fits it
  foreign static openFirefox()
  foreign static unsaved                             // the editor has changes that are not saved
  foreign static fontSize                            // pixels
  foreign static firmware
  foreign static safeMode
  foreign static booting                             // this file is loaded because the PC starts, not because it was saved
  foreign static notify(title, text)                 // a message in the corner for some seconds, for what somebody should know wherever they are
  foreign static unread                              // how many of those nobody has looked at
  foreign static statusText
  foreign static statusAge                         // milliseconds since it was said
  foreign static statusColor
  foreign static run(line)                           // run a terminal command
  foreign static key_(ms)
  // wait for a key; ms = -1 waits forever. null when the time ran out
  static key(ms) {
    var k = key_(ms)
    return k == null ? null : Key.new_(k[0], k[1], k[2], k[3], k[4])
  }
  foreign static sleep(ms)
  foreign static interrupted
  foreign static tab                                  // of the window that has the keys; "TERMINAL", or "" on an empty workspace
  foreign static tiles                                // how many windows this workspace shows
  foreign static workspace(n)                         // 1 to 9: 0 nothing is there, 1 windows, 2 it is shown, 3 by the other screen
  foreign static tabs
  foreign static goTab(name)
  foreign static edit(path)
  foreign static themes
  foreign static setTheme(name)
  foreign static themeColor(c)
}

// Something that runs. kind: "system", "program", "interface", "built-in", "background" or "linux". Sys.run("pkill %(p.id)") ends a program
class Process {
  construct new_(p) { _p = p }
  id { _p[0] }
  name { _p[1] }
  kind { _p[2] }
  cpu { _p[3] }                                      // percent of one thread
  memory { _p[4] }                                   // bytes
  time { _p[5] }                                     // milliseconds of work so far
  busy { _p[6] }
}

class Term {
  foreign static open()                              // one more terminal
  foreign static write(s)
  static print(s) { write("%(s)\n") }
  static print() { write("\n") }
  foreign static clear()
}

class DirEntry {
  construct new_(e) { _e = e }
  name { _e[0] }
  size { _e[1] }
  isDir { _e[2] }
  changed { _e[3] }
  toString { name }
}

// Paths use "/"; relative paths start in the terminal's current folder.
class File {
  foreign static read(path)                          // the contents, or null
  foreign static read(path, maxBytes)
  foreign static write(path, data)                   // true when it worked
  foreign static writeSealed(path, data)             // encrypted, for this PC only; false: it was not written
  foreign static readSealed(path)                    // the contents (also of a file that is not encrypted); null: none, or not from this PC
  foreign static sealedName(name)                    // a name that does not tell anything, always the same on this PC, or null
  foreign static remove(path)                        // files and whole folders, for good
  foreign static trash(path)                         // into the trash; its name there, or null: only /home and /src have one
  foreign static untrash(name)                       // out of the trash; where it is now, or null
  foreign static trashDrop(name)                     // one of the trash for good; "": all
  foreign static trashList                           // [[name, where it was, true for a folder], ...], the newest first
  foreign static changes(path)                       // how often it was written since the first question about it
  foreign static makeDir(path)
  foreign static exists(path)                        // 0 no, 1 file, 2 folder
  foreign static copy(from, to)
  foreign static rename(from, to)                    // files and folders; also moves them
  foreign static list_(path)
  static isDir(path) { exists(path) == 2 }
  static list(path) {
    var l = list_(path)
    return l == null ? null : l.map {|e| DirEntry.new_(e) }.toList
  }
}

class Response {
  construct new_(r) { _r = r }
  status { _r[0] }
  url { _r[1] }
  type { _r[2] }
  error { _r[3] }
  body { _r[4] }
  ok { _r[5] }
}

// http and https; waits for the network by itself. Ctrl+C interrupts.
class Web {
  foreign static fetch_(url, post)
  foreign static fetch_(url, post, headers)
  static get(url) { Response.new_(fetch_(url, null)) }
  static get(url, headers) { Response.new_(fetch_(url, null, headers)) }   // headers: "Name: value" lines
  static post(url, data) { Response.new_(fetch_(url, data)) }
  foreign static join(base, link)                    // the full address of a link on a page
  foreign static network
}

// The web page in the WEB tab. Loading goes on by itself: ask  loading ,  title  and so on when drawing.
class Page {
  foreign static open(url)                         // go there; the page before it can be reached with move(-1)
  foreign static show(url, html, at, remember)     // a page made here. at: how far down, in CSS pixels
  foreign static move(d)                           // -1 back, 1 forward, 0 load again. 0: there is none; 2: it is one that  show  made
  foreign static past(d)                           // the address of the one before (-1), after (1)
  foreign static stop()
  foreign static view(x, y, w, h)                  // the page goes into these cells of the screen
  foreign static click()                           // does what is behind the last click
  foreign static key()                             // gives the last key to the field being filled in or the open list; false if there is none
  foreign static next(d)                           // on to the next link or field, or back to the one before
  foreign static enter()                           // presses it
  foreign static glide(pixels)                     // scrolls
  foreign static side(pixels)
  foreign static find(text, d)                     // highlights the next place (d = 1) or the one before (d = -1) where this stands
  foreign static save(path)                        // the page's source
  foreign static info_(what)
  foreign static state_(what)
  foreign static reader_(on)
  foreign static scripts_(on)
  static url { info_(0) }
  static title { info_(1) }
  static message { info_(2) }                      // the last thing that went wrong
  static numbers { info_(3) }                      // how many files, how long it took
  static loading { state_(0) == 1 }
  static percent { state_(1) }                     // how far down we are
  static progress { state_(2) }                    // of loading, 0 to 100
  static typing { state_(3) == 1 }                 // a field is being filled in
  static menu { state_(4) == 1 }                   // a list is open
  static at { state_(5) }
  static ready { state_(6) == 1 }                  // false: the letters are missing (/system/fonts)
  static reader { state_(7) == 1 }                 // pages come through a reader service
  static reader=(on) { reader_(on) }
  static scripts { state_(10) == 1 }               // JavaScript is on
  static scripts=(on) { scripts_(on) }
  static scriptState { state_(11) }                // 0 none here, 1 fine, 2 something went wrong in them, 3 stopped
  static height { state_(9) }                      // of the window, in pixels
}

// The older, text-only page layout. Items are [type, line, form, checked, url, name, value].
class Html {
  foreign static load(source, isHtml, width)
  foreign static title
  foreign static lines
  foreign static items
  foreign static draw(x, y, top, height, selected)
  foreign static item(i)
  foreign static setValue(i, value)
  foreign static toggle(i)
  foreign static forms
  foreign static form(f)
  foreign static at(x, y)                          // the item at a screen cell (after draw), or -1
  foreign static refresh                           // [seconds, address] from <meta http-equiv="refresh">, or null
}

// Code that runs on another processor thread, while this script goes on. It is given as text, because it gets a
// virtual machine of its own: it sees nothing of this script, only  arg , and hands something back with  return .
// Numbers, strings, true/false, null and lists can go in and out. It may import what it needs.
//   var t = Task.run("var n = 0\n for (i in 1..arg) n = n + i\n return n", 5000000)
//   ...
//   System.print(t.result)                          // waits if it is not finished yet
class Task {
  construct run(code, arg) { _id = Task.start_(code, arg) }
  construct run(code) { _id = Task.start_(code, null) }
  done { _got != null || Task.done_(_id) }           // asks, never waits
  result { got_[1] }                                 // null if it failed
  ok { got_[0] }
  stop() {
    if (_got == null) Task.stop_(_id)
    _got = [false, null]
  }
  got_ { _got == null ? (_got = Task.result_(_id)) : _got }
  // The code once for each item of a list, spread over all threads:  Task.map([1, 2, 3], "return arg * arg")
  static map(list, code) {
    var n = Sys.cores.min(list.count)
    var tasks = []
    var at = 0
    for (i in 0...n) {
      var end = ((i + 1) * list.count / n).floor
      tasks.add(Task.run("var f = Fn.new {|arg|\n" + code + "\n}\nreturn arg.map {|x| f.call(x) }.toList", list[at...end]))
      at = end
    }
    var out = []
    for (t in tasks) {
      var r = t.result
      if (r == null) Fiber.abort("Task.map: the code failed")
      out.addAll(r)
    }
    return out
  }
  foreign static start_(code, arg)
  foreign static done_(id)
  foreign static result_(id)
  foreign static stop_(id)
}

// Timer.every(1000) { ... } runs every second as long as this file or program is loaded, whatever tab is open.
class Timer {
  foreign static every(ms, fn)
  foreign static after(ms, fn)                      // once
}

// Programs live in /home/programs, a folder for each, and start with main.wren. import "Modules/x" is a file in that folder.
// Small ones that only add a command are single files in /home/programs/built-in (hi.wren, matrix.wren ...).
class Programs {
  foreign static folder                              // the folder this program is in
  foreign static running                             // the names of those that run
  foreign static names                               // all of them
  foreign static apps                                // the others on this PC (apps.c): [[what "programs start" takes, name, "program", "game", "game away" (on another drive) or "linux program", it runs], ...]
  foreign static scan()                              // looks for them anew: how many there are
  foreign static scanned                             // has anybody looked yet?
}

// One question to the network; ask  done  now and then. what: "ok", "closed", "timeout", "unreachable", "expired" (ttl), "blocked".
class Probe {
  construct new_(kind, ip, port, ttl, ms, data) {
    _id = Net.start_(kind, ip, port, ttl, ms, data)
    _ip = ip
    _port = port
    if (_id == null) _r = ["blocked", 0, "", null]
  }
  done {
    if (_r == null) _r = Net.poll_(_id)
    return _r != null
  }
  what { _r[0] }
  ok { _r[0] == "ok" }
  ms { _r[1] }                                       // how long it took
  from { _r[2] }                                     // who answered
  mac { _r[3] is String ? _r[3] : null }             // for arp
  ttl { _r[3] is Num ? _r[3] : null }                // for ping: what was left of 64, 128 or 255 when the answer came
  answers { _r[3] is List ? _r[3] : [] }             // for udp: a list of [address, bytes]
  ip { _ip }
  port { _port }
  cancel() {
    if (_r == null) Net.cancel(_id)
  }
}

// A page that is being fetched, see Net.get.
class Fetch {
  construct new_(url, post, head) {
    _id = Net.get_(url, post, head)
    _bytes = 0
    if (_id == null) _r = [0, "", "too many at once", "", url, 0]
  }
  done {
    if (_r == null) {
      _bytes = Net.far_(_id)
      _r = Net.got_(_id)
    }
    return _r != null
  }
  bytes { _r == null ? _bytes : _r[3].bytes.count }  // so far
  status { _r[0] }
  type { _r[1] }
  error { _r[2] }                                    // "" when it went well
  body { _r[3] }
  url { _r[4] }
  ms { _r[5] }
  ok { _r[2] == "" && _r[0] >= 200 && _r[0] < 400 }
  cancel() {
    if (_r == null) Net.drop_(_id)
  }
}

// The network, without waiting for it. The firewall lets probes into the own network, to name servers (53) and time servers (123).
class Net {
  foreign static info_
  foreign static start_(kind, ip, port, ttl, ms, data)
  foreign static poll_(id)
  foreign static cancel(id)
  foreign static get_(url, post, head)
  foreign static got_(id)
  foreign static far_(id)
  foreign static drop_(id)
  foreign static wifi_
  foreign static wifiLook()                          // listens for Wi-Fi networks again, in the background: wifi has them within 3 s; false without a Wi-Fi card
  foreign static random                              // 0 to 65535
  foreign static magic_(mac)
  foreign static wake_(bytes)

  static info { NetInfo.new_(info_) }
  static arp(ip, ms) { Probe.new_(1, ip, 0, 64, ms, null) }
  static ping(ip, ms) { Probe.new_(2, ip, 0, 64, ms, null) }
  static ping(ip, ttl, ms) { Probe.new_(2, ip, 0, ttl, ms, null) }
  static tcp(ip, port, ms) { Probe.new_(3, ip, port, 64, ms, null) }
  static udp(ip, port, data, ms) { Probe.new_(4, ip, port, 64, ms, data) }
  static get(url) { Fetch.new_(url, null, null) }
  static get(url, head) { Fetch.new_(url, null, head) }
  static post(url, data) { Fetch.new_(url, data, null) }
  static post(url, data, head) { Fetch.new_(url, data, head) }   // head: "Name: value\r\n" lines
  static measure(url) { Fetch.new_(url, null, "") }  // for speed tests: what comes is thrown away, body is empty
  static wake(mac) { wake_(magic_(mac)) }            // Wake-on-LAN
  static wifi { wifi_.map {|w| WifiNet.new_(w) }.toList }   // those heard, the strongest first
}

class NetInfo {
  construct new_(r) { _r = r }
  online { _r[0] == 2 }
  ip { _r[1] }
  mask { _r[2] }
  gateway { _r[3] }
  dns { _r[4] }
  mac { _r[5] }
  adapter { _r[6] }
  kind { _r[7] }
  received { _r[8] }                                 // bytes since the start
  sent { _r[9] }
}

class WifiNet {
  construct new_(r) { _r = r }
  name { _r[0] }
  bssid { _r[1] }
  channel { _r[2] }
  signal { _r[3] }                                   // dBm
  security { _r[4] }
  connected { _r[5] }
  age { _r[6] }                                      // seconds since it was heard
}

// Commands.add("name", "help") {|args| ... }
class Commands {
  foreign static add(name, help, fn)
  foreign static has(name)
}

// Tabs.add("NAME", object): the object needs draw(view) and key(key); key returns true when it used the key.
class Tabs {
  foreign static add(name, tab)
  foreign static add(name, tab, panel)               // it draws in Screen.panel as well, that many columns, instead of LIVE_STATS
  foreign static panel                               // of the tab that is shown; 0: none
  foreign static system(tab)                         // the object behind the tab SYSTEM
}

// A window that lies on top of everything. Windows.add("name", object) makes it known, Windows.open("name") opens it; the object comes from Window:
//   open(text)   it was opened, with a word that says what for
//   draw(view)   view is the whole screen
//   key(k)       true: it used the key. Esc and a click beside it close it, unless it used them
class Windows {
  foreign static add(name, object, again)            // again: draw it anew after so many milliseconds; 0: only when something happens
  static add(name, object) { add(name, object, 0) }
  foreign static open(name, text)
  static open(name) { open(name, "") }
  foreign static close()
  foreign static current                             // "" when there is none
  foreign static column(part)                        // where "network" or "bluetooth" begins in the top bar, or -1
}
class Window {
  construct new() {}
  open(text) {}
  draw(view) {}
  key(k) { false }
  rect { _r }
  // the frame of it, kept inside the screen
  frame(x, y, w, h, title) {
    x = x.min(Screen.cols - w).max(0).floor
    y = y.max(1).floor
    _r = Rect.new(x, y, w, h)
    Screen.fill(x, y, w, h, " ", Color.text, Color.node)
    Screen.box(x, y, w, h, Color.text, Color.node, title)
    return _r
  }
  static hit(r) { r != null && Sys.mouseX >= r.x && Sys.mouseY >= r.y && Sys.mouseX < r.right && Sys.mouseY < r.bottom }
  // a finger is less exact than an arrow: the row above and below count too
  static near(r) { hit(Rect.new(r.x, r.y - 1, r.w, 3)) }
  hit { Window.hit(_r) }
  // a button; gives its rectangle
  static button(x, y, label, on) {
    var w = label.count + 4
    Screen.fill(x, y, w, 1, " ", Color.text, on ? Color.text : Color.line)
    Screen.text(x + 2, y, on ? Color.back : Color.hi, on ? Color.text : Color.line, label)
    return Rect.new(x, y, w, 1)
  }
}

// A menu. Popup.show opens one where one wants it, such as beside the arrow; the menus of the top bar (menus.wren) are made of it too.
class Popup is Window {
  construct new() {
    super()
    _items = []
  }
  // [name, function, true for a mark]; null for a line between them, null in place of the function for one that only tells something
  items { _items }
  items=(l) { _items = l }
  // items: a list of those
  static show(items, x, y) {
    var p = Popup.new()
    p.items = items
    p.place(x, y)
    Windows.add("popup", p)
    Windows.open("popup")
  }
  place(x, y) {
    _items = _items.take(Screen.rows - 4).toList
    if (_items.count > 0 && _items[-1] == null) _items.removeAt(-1)
    _wide = 0
    for (e in _items) if (e != null) _wide = _wide.max(e[0].count + 7)
    _x = x
    _y = y.min(Screen.rows - _items.count - 2)
    _sel = -1
    move(1)
    Sys.log("menu: %(_items[0][0])")
  }
  can(i) { i >= 0 && i < _items.count && _items[i] != null && _items[i][1] != null }
  move(d) {
    var i = _sel + d
    while (i >= 0 && i < _items.count && !can(i)) i = i + d
    if (can(i)) _sel = i
  }
  draw(view) {
    var r = frame(_x, _y, _wide, _items.count + 2, null)
    for (i in 0..._items.count) {
      var e = _items[i]
      var y = r.y + 1 + i
      var on = i == _sel
      var bg = on ? Color.input : Color.node
      if (e == null) {
        Screen.fill(r.x + 1, y, r.w - 2, 1, "─", Color.line, Color.node)
        continue
      }
      Screen.fill(r.x + 1, y, r.w - 2, 1, " ", Color.text, bg)
      if (e.count > 2 && e[2]) Screen.put(r.x + 2, y, "•", Color.ok, bg)
      Screen.text(r.x + 4, y, e[1] == null ? Color.sub : (on ? Color.hi : Color.text), bg, e[0])
    }
  }
  pick(i) {
    if (!can(i)) return
    Windows.close()
    Sys.log("menu: picks %(_items[i][0])")
    _items[i][1].call()
  }
  key(k) {
    if (k.name == "click" || k.name == "doubleclick") {
      if (hit) pick(Sys.mouseY - rect.y - 1) else Windows.close()
    } else if (k.name == "up" || k.name == "wheelup" || (k.name == "tab" && k.shift)) {
      move(-1)
    } else if (k.name == "down" || k.name == "wheeldown" || k.name == "tab") {
      move(1)
    } else if (k.name == "enter") {
      pick(_sel)
    } else {
      return false
    }
    return true
  }
}

// One line that is being typed.
class Input {
  construct new(most) {
    _most = most
    text = ""
  }
  text { _text }
  text=(t) {
    _text = t
    _at = t.count                                     // where the cursor is, in letters
    _mark = null                                      // what is marked goes from here to the cursor
    _from = 0                                         // the first letter that is shown, and where
    _x = 0
    _w = 0
  }
  cursor { _at }
  // [from, to) of what is marked, or null
  marked { _mark == null || _mark == _at ? null : [_mark.min(_at), _mark.max(_at)] }
  selected { marked == null ? "" : cut_(marked[0], marked[1]) }
  cut_(a, b) { a >= b ? "" : _text.skip(a).take(b - a).join("") }
  put_(a, b, t) {                                     // t instead of the letters a to b
    _text = cut_(0, a) + t + cut_(b, _text.count)
    _at = a + t.count
    _mark = null
  }
  static letter(c) {
    var n = c.codePoints[0]
    return n > 127 || n == 95 || (n >= 48 && n <= 57) || (n >= 65 && n <= 90) || (n >= 97 && n <= 122)
  }
  // the beginning of the word before the cursor, or of the next one
  word_(way) {
    var l = _text.toList
    var p = _at
    if (way < 0) {
      while (p > 0 && !Input.letter(l[p - 1])) p = p - 1
      while (p > 0 && Input.letter(l[p - 1])) p = p - 1
    } else {
      while (p < l.count && Input.letter(l[p])) p = p + 1
      while (p < l.count && !Input.letter(l[p])) p = p + 1
    }
    return p
  }
  // draws it in one row, as wide as that; what does not fit goes out at the left
  draw(x, y, wide, fg, bg) {
    if (_at < _from) _from = _at
    if (_at - _from > wide - 1) _from = _at - wide + 1
    _from = _from.min((_text.count - wide + 1).max(0))
    _x = x
    _w = wide
    var m = marked
    Screen.text(x, y, fg, bg, cut_(_from, (_from + wide).min(_text.count)))
    if (m != null && m[1] > _from) Screen.text(x + m[0].max(_from) - _from, y, bg, fg, cut_(m[0].max(_from), m[1].min(_from + wide)))
    if (Sys.cursorShown && m == null) {
      var c = cut_(_at, _at + 1)
      Screen.text(x + _at - _from, y, bg, fg, c == "" ? " " : c)
    }
  }
  // the mouse in its row: down puts the cursor there, otherwise it marks up to there
  mouse(down) {
    var p = (_from + Sys.mouseX - _x).max(0).min(_text.count)
    if (down) _mark = null else if (_mark == null) _mark = (_from + Sys.dragX - _x).max(0).min(_text.count)
    _at = p
  }
  // true when the key was for it
  key(k) {
    var m = marked
    var to = null
    if (k.name == "left") to = k.ctrl ? word_(-1) : (_at - 1).max(0)
    if (k.name == "right") to = k.ctrl ? word_(1) : (_at + 1).min(_text.count)
    if (k.name == "home") to = 0
    if (k.name == "end") to = _text.count
    if (to != null) {
      if (k.alt) return false
      if (k.shift) {
        if (_mark == null) _mark = _at
      } else {
        if (m != null && !k.ctrl && (k.name == "left" || k.name == "right")) to = m[k.name == "left" ? 0 : 1]
        _mark = null
      }
      _at = to
    } else if (k.ctrl && k.char == "a") {
      _mark = 0
      _at = _text.count
    } else if (k.ctrl && (k.char == "c" || k.char == "x")) {
      if (m == null) return false
      Sys.copy(selected)
      if (k.char == "x") put_(m[0], m[1], "")
    } else if (k.name == "backspace" || k.name == "delete" || (k.ctrl && k.char == "w")) {
      if (m != null) {
        put_(m[0], m[1], "")
      } else if (k.name == "delete") {
        put_(_at, k.ctrl ? word_(1) : (_at + 1).min(_text.count), "")
      } else {
        put_(k.ctrl ? word_(-1) : (_at - 1).max(0), _at, "")
      }
    } else if (k.ctrl && k.char == "u") {
      text = ""
    } else if (k.name == "paste" || (k.isChar && !k.ctrl && !k.alt)) {
      var t = k.name == "paste" ? Sys.clipboard.replace("\n", " ") : k.char
      var a = m == null ? _at : m[0]
      var b = m == null ? _at : m[1]
      put_(a, b, Text.cut(t, (_most - _text.count + b - a).max(0)))
    } else {
      return false
    }
    return true
  }
}

// Commands that wait until this script is done with its key: a command may want to draw this window again.
class Later {
  foreign static run(line)
  foreign static show(line)                          // in the terminal, where one can see it
}

// What can be changed while the PC runs: src/kernel/settings.c has the names.
class Setting {
  foreign static get_(name)
  static get(name) { get_(name)[1] }                 // the word for the command that is in force now
  static has(name) { get_(name)[0] }                 // false: not on this PC, or not in this start. get says why
  static on(name) { get_(name)[0] && get_(name)[1] == "on" }
  foreign static change(command, say)                // changes it with its command, later; the bottom line says how it went
  foreign static change(command)                     // the same, but the answer is for  answer
  foreign static answer                              // [color, text] once, or null
}

// The messages that came up in the corner.
class Notes {
  foreign static list                                // the newest first
  foreign static seen()
  foreign static open(i)
  foreign static send(color, command, title, text)   // command: what a click does
}

// USB drives and SD cards. Each is a folder in /usb.
class Drives {
  foreign static list                                // [[name, size, free (-1: not known), "FAT" or "exFAT", true when it can only be read], ...]
  foreign static all                                 // with their room, the PC's own first: [[name, folder, size, free (-1: not known), file system, true when it can only be read, "home", "system", "in" (the PC) or "usb", the number of its disk or 0], ...]
  foreign static disks                               // all of them, numbered as in the command disks: [[number, model, "NVMe" or the like, size, what is on it], ...]
  foreign static logs                                // [what logs take, what they may take], or null: not counted yet
  foreign static eject(name)                         // before it is pulled out: null, or what is wrong
}

// Longer work with files, in the background, one after the other. Nothing that is there is replaced: the new file gets another name.
class Jobs {
  foreign static copy(from, to, move)                // files and folders. false: too much is waiting
  foreign static zip(path, to)                       // packs a file or a folder
  foreign static unzip(path, to)                     // unpacks into the folder
  foreign static busy
  foreign static line                                // what is going on and how far, "" for nothing
  foreign static stop()                              // ends it; what is half done is removed
  foreign static count                               // how many have ended
  foreign static last                                // how the last one ended: [true when it worked, a text, what was made]
  foreign static zipList(path, most)                 // what is in a zip file, a line for each: size, tab, name. First "how many, tab, size, tab, 1 with a password". "!..." says what is wrong
  foreign static zipFolder(path)                     // the folder to unpack a zip file into: called like it, and still free
  foreign static readOnly(path)
}

class Search {
  foreign static look()                              // goes through /home and /src again, in the background
  foreign static busy
  foreign static fits(words, name)                   // how well: 0 is best, -1 not at all
  foreign static files(words, most)                  // [[path, where its name begins, rank], ...]
}

// Whether claude.ai/code can choose this PC (src/kernel/claude.c)
class Claude {
  foreign static state_
  static state { ClaudeState.new_(state_) }
}
class ClaudeState {
  construct new_(l) { _l = l }
  state { ["off", "waits", "starts", "signs", "up", "again", "out", "missing", "wrong"][_l[0]] }
  up { _l[0] == 4 }
  text { _l[1] }
  more { _l[2] }
  address { _l[3] }
  wanted { _l[4] }                                   // it stays connected
  seconds { _l[5] }                                  // since when it is connected
}

class Bluetooth {
  foreign static state_
  static state { BluetoothState.new_(state_) }
  foreign static paired                              // [[name, kind, connected], ...] kind: 1 keyboard, 2 mouse, 3 both, 4 headphones or a speaker
  foreign static near                                // the same; true: paired already
  foreign static do(what, i)                         // "look", "pair", "on", "off", "forget", "cancel", "yes", "no", "join" (headphones that are paired); false: not now
  static do(what) { do(what, 0) }
}
class BluetoothState {
  construct new_(l) { _l = l }
  chip { _l[0] }
  why { _l[1] }
  said { _l[2] }
  name { _l[3] }
  on { _l[4] }
  up { _l[5] }
  job { ["", "looks", "pairs", "starts", "stops", "busy"][_l[6]] }
  percent { _l[7] }
  number { _l[8] }
  asked { _l[9] }
  talks { _l[10] }
  result { _l[11] }                                  // 1 it worked, 2 it did not, 3 it was stopped
}

// What is in and on this PC (src/kernel/devices.c). The command devices switches them: Setting.change("devices off " + id, "...")
class Devices {
  foreign static at(i)                               // [kind, id, name, state, switch (0 none, 1 on, 2 off), sound (0 cannot go there, 1 can, 2 goes there), what to say before it is switched off, or ""], or null
  static all {
    var o = []
    var d = null
    while (d = at(o.count)) o.add(d)
    return o
  }
  foreign static outputs                             // where the sound can go: [[id, name, it goes there now], ...]
}

// The laptop's screen and the monitor.
class Screens {
  foreign static at(i)                               // [name, width, height, main, the keys are here, lit, x, y (where it stands, in pixels), the tab it shows], or null. 0: the laptop's own
  static all {
    var o = []
    while (o.count < 5 && at(o.count) != null) o.add(at(o.count))
    return o
  }
  foreign static state_
  static shows { state_[0] }                         // "beside", "both", "only" (the monitor), "laptop"
  static side { state_[1] }                          // the first monitor is "right", "left", "above" or "below" of the laptop
  static first { state_[2] }                         // which one is the main screen
  static split { state_[3] }                         // each has something of its own
  foreign static show(what)
  foreign static place(i, side, j)                   // screen i goes to that side of screen j
  foreign static push(i, side)                       // one step to that side, past what is there
  foreign static main(i)
  foreign static save()
  foreign static turned(i)                           // it is upside down
  foreign static turn(i)                             // upside down, or back
  foreign static swap()
  foreign static modes                               // [[width, height], ...]
  foreign static resolution(w, h)
  foreign static keepResolution()
  foreign static now(i)                              // [width, height, pictures a second * 10 or 0, 0 to 2: nothing, its size, its rate too can be changed, made for width, height, fastest * 10]
  foreign static sizes(i)                            // [[width, height], ...], the largest first
  foreign static rates(i, w, h)                      // pictures a second * 10 that the monitor lists for a size
  foreign static use(i, w, h, rate)
  foreign static fit(i)                              // how a smaller size is shown: 0 with black bars, 1 over the whole screen, 2 as it is; -1: that cannot be chosen (only on the graphics card's own screens)
  foreign static use(i, w, h, rate, how)
  foreign static desktop                             // no laptop: all screens are monitors
}

// Interface.set(object): object.draw() paints the frame around the tabs and sets Screen.view.
class Interface {
  foreign static set(ui)
}

// Kept while the machine sleeps:  Session.onSleep { Session.set("key", "value") }  then Session.get("key") on the way back.
class Session {
  foreign static get(key)
  foreign static set(key, value)
  foreign static onSleep(fn)
}

// The keys that work everywhere (0) and in the editor (1): src/kernel/keys.c. /src/live/config.wren sets them.
class Keys {
  foreign static clear()
  foreign static set(scope, name, keys)              // "search", "Start+J, Alt+Space". null: there is no such thing; "": good; otherwise what is wrong
  foreign static run(scope, key, what)               // a key for a command, or one more for something that has a name. false: that is no key
  foreign static list(scope)                         // [[name, what it does, its keys, the usual ones], ...]
  foreign static of(name)                            // the first key of something, for a hint
}

class Themes {
  foreign static clear()
  foreign static get(name)                           // [its 13 colors, scan], or null
  foreign static set(name, scan, colors)             // the same way round
  foreign static add_(name, scan, list)
  static add(name, scan, c) {
    add_(name, scan, [c["back"], c["node"], c["text"], c["sub"], c["line"], c["inet"], c["gw"], c["pc"], c["ok"], c["unk"], c["bad"], c["hi"], c["input"]])
  }
}

// used by the system to call into your objects
class Host_ {
  static draw(o, x, y, w, h) { o.draw(Rect.new(x, y, w, h)) }
  static key(o, ch, name, c, a, s) { o.key(Key.new_(ch, name, c, a, s)) == true }
  static call(f, args) { f.call(args) }
  static chrome(o) { o.draw() }
  static open(o, text) { o.open(text) }
  static sleep(f) { f.call() }
}
