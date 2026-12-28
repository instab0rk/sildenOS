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
  isMouse { _name == "click" || _name == "doubleclick" || _name == "rightclick" || _name == "wheelup" || _name == "wheeldown" }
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
  foreign static scrollBegin(x, y, w, h, top, lines)  // what follows scrolls smoothly under fingers: line "top" of "lines" is the first one shown.
  foreign static scrollEnd()                          // Draw from the line above the area to the line below it, both included
  foreign static scrollTo(line)                       // glides there, by way of "wheelup" and "wheeldown"; false when it cannot: then go there at once
  foreign static pixels(x, y, w, h, list)           // raw pixels, 0xRRGGBB numbers
  foreign static picture(x, y, w, h, path, stamp)   // a picture file, as large as fits: gives its size as text, "" while it is still being read, null when it is
                                                    // not one that can be shown. stamp: any text that changes with the file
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
  foreign static firefoxTab                          // true: the WEB tab is Firefox, false: SildenWeb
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
  foreign static scrollLines                         // with the keys "wheelup" and "wheeldown": how many lines to scroll
  foreign static mouseX                              // the mouse pointer's cell; keys "click", "doubleclick" (after a click), "rightclick", "wheelup", "wheeldown"
  foreign static mouseY
  foreign static mouse                               // true while the pointer is shown
  foreign static battery_
  static battery { battery_ == null ? null : Battery.new_(battery_) }   // null on a PC without a battery
  foreign static bluetooth                           // 0 not in use, 1 on, 2 a device is connected; -1 not in this start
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
  foreign static notify(title, text)                 // a message in the corner for some seconds, for what somebody should know wherever they are
  foreign static unread                              // how many of those nobody has looked at
  foreign static statusText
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
  foreign static tab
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
  foreign static makeDir(path)
  foreign static exists(path)                        // 0 no, 1 file, 2 folder
  foreign static copy(from, to)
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
  static ready { state_(6) == 1 }                  // false: the letters are missing (/silden/fonts)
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
}

// Programs live in /home/programs, a folder for each, and start with main.wren. import "Modules/x" is a file in that folder.
// Small ones that only add a command are single files in /home/programs/built-in (hello.wren, matrix.wren ...).
class Programs {
  foreign static folder                              // the folder this program is in
  foreign static running                             // the names of those that run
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
}

// Tabs.add("NAME", object): the object needs draw(view) and key(key); key returns true when it used the key.
class Tabs {
  foreign static add(name, tab)
  foreign static add(name, tab, panel)               // it draws in Screen.panel as well, that many columns, instead of LIVE_STATS
  foreign static panel                               // of the tab that is shown; 0: none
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

class Themes {
  foreign static clear()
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
  static sleep(f) { f.call() }
}
