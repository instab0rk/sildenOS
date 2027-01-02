import "silden" for Screen as RealScreen, Color, Text as RealText, Rect, Key
// See files.sh. A PC with four drives, and a few files
class Text {
  static cut(s, n) { RealText.cut(s, n) }
  static left(s, n) { RealText.left(s, n) }
  static right(s, n) { RealText.right(s, n) }
  static size(n) { RealText.size(n) }
  static lower(s) { s.codePoints.map {|c| String.fromCodePoint(c >= 65 && c <= 90 ? c + 32 : c) }.join() }
}
class Screen {
  static view { __v }
  static view=(r) { __v = r }
  static text(x, y, fg, s) { RealScreen.text(x, y, fg, s) }
  static text(x, y, fg, bg, s) { RealScreen.text(x, y, fg, bg, s) }
  static put(x, y, c, fg, bg) { RealScreen.put(x, y, c, fg, bg) }
  static fill(x, y, w, h, c, fg, bg) { RealScreen.fill(x, y, w, h, bg == Color.pc ? "#" : (bg == Color.line ? "." : c), fg, bg) }   // what is only a colour can be seen too
  static clear(r) { RealScreen.clear(r) }
  static box(r, fg, title) { RealScreen.box(r, fg, title) }
  static scrollBegin(x, y, w, h, t, l) {}
  static scrollEnd() {}
  static picture(x, y, w, h, p, s) { null }
  static isPicture(p) { false }
}
class DirEntry {
  construct new(n, d, s) {
    _n = n
    _d = d
    _s = s
  }
  name { _n }
  isDir { _d }
  size { _s }
  changed { "2027-01-02 10:00" }
}
class File {
  static isDir(p) { p == "/" || p == "/home" || p == "/home/many" || p == "/home/Pictures" || p.startsWith("/usb") || p.startsWith("/drives") }
  static exists(p) { isDir(p) ? 2 : 1 }
  static read(p, n) { p == "/system/files.cfg" ? __cfg : "first line\nsecond line" }
  static write(p, d) {
    __cfg = d
    return true
  }
  static list(p) {
    if (p == "/drives/sildenOS") return ["FAT32", "STDfs"].map {|n| DirEntry.new(n, true, 0) }.toList
    if (p == "/usb") return [DirEntry.new("STICK", true, 0)]
    if (p == "/") return ["efi", "home", "src", "system", "usb"].map {|n| DirEntry.new(n, true, 0) }.toList
    if (p == "/home") return [DirEntry.new("many", true, 0), DirEntry.new("Pictures", true, 0), DirEntry.new("a rather long name for a letter.txt", false, 5000), DirEntry.new("song.mp3", false, 7000000), DirEntry.new("archive.tar.xz", false, 99000000), DirEntry.new("README", false, 10)]
    if (p == "/home/many") return (0...100).map {|i| DirEntry.new("file%(i).c", false, i * 1000) }.toList
    return isDir(p) ? [] : null
  }
  static trashList { [] }
}
class Sys {
  static at(x, y) {
    __x = x
    __y = y
  }
  static mouseX { __x }
  static mouseY { __y }
  static ticks { __t = (__t || 0) + 10 }
  static touch { false }
  static scrollLines { 3 }
  static edit(p) { __did = p }
  static did { __did }
  static run(s) { __did = s }
  static hasPicture { false }
  static goTab(s) {}
}
class Jobs {
  static count { 0 }
  static busy { false }
  static readOnly(d) { d.startsWith("/drives/sildenOS") }
}
class Drives {
  static all {
    var g = 1073741824
    return [["Your files", "/home", 1800 * g, 640 * g, "STDfs", false, "home", 1], ["sildenOS", "/", 32 * g, 2 * g, "FAT", false, "system", 1], ["Games", "/drives/Games", 931 * g, 120 * g, "NTFS", true, "in", 3], ["STICK", "/usb/STICK", 58 * g, 57 * g, "exFAT", false, "usb", 4]]
  }
  static disks { [[1, "SKHynix 256", "NVMe", 256e9, "EFI x1 other x1"], [2, "WDC SN730", "NVMe", 1e12, "Linux x2 EFI x1"], [3, "WD Green SN3000", "NVMe", 2e12, "Windows/data x2"], [4, "Ventoy stick", "USB", 64e9, "in use (MBR)"]] }
  static list { [["STICK", 62277025792, 61203283968, "exFAT", false]] }
  static logs { [3221225472, 21474836480] }
  static eject(n) { null }
}
class Popup { static show(i, x, y) { __i = i }
  static items { __i } }
class Tabs { static add(n, t) {} }
class Commands { static add(n, h, f) {} }
class Session {
  static get(k) { null }
  static set(k, v) {}
  static onSleep(f) {}
}
class Test {
  foreign static shown
  foreign static area(x, y, w, h, px, py, pw, ph)
}
//PROGRAM
var W = 140
var H = 44
var draw = Fn.new {|w, h|
  W = w
  H = h
  Test.area(0, 0, w, h, 0, 0, 0, 0)
  Screen.view = Rect.new(0, 0, w, h)
  files.draw(Screen.view)
}
var show = Fn.new {|w, h|
  draw.call(w, h)
  System.print("---- %(w) x %(h)")
  System.print(Test.shown.split("\n").map {|l| " " + l }.join("\n"))
}
var press = Fn.new {|n|
  files.key(Key.new_(n.count == 1 ? n : "", n.count == 1 ? "" : n, false, false, false))
  draw.call(W, H)
}
var must = Fn.new {|ok, what|
  if (!ok) Fiber.abort(what + ": " + files.dir + " " + (files.selected == null ? "-" : files.selected.name))
  System.print("ok " + what)
}
show.call(140, 30)
must.call(files.dir == "", "the drives come first")
show.call(80, 24)
press.call("down")
press.call("down")
press.call("up")
press.call("enter")
must.call(files.dir == "/drives/sildenOS", "Enter opens the drive that is chosen, in the same box")
must.call(files.selected.name == "FAT32", "the system is two partitions")
show.call(140, 12)
press.call("down")
press.call("enter")
must.call(files.dir == "/drives/sildenOS/STDfs", "one of them opens")
must.call(files.driveOf(files.dir)[1] == "/home" && files.driveOf("/drives/sildenOS/FAT32/efi")[6] == "system", "each shows its own room")
press.call("backspace")
must.call(files.dir == "/drives/sildenOS", "back to the two")
press.call("backspace")
must.call(files.dir == "", "above a drive are all drives")
press.call("s")
must.call(files.dir == "/", "S opens the system to change it")
press.call("backspace")
must.call(files.dir == "", "and above that are the drives too")
press.call("h")
must.call(files.dir == "/home", "H goes home")
show.call(140, 30)
press.call("g")
show.call(140, 30)
press.call("right")
press.call("right")
must.call(files.selected.name.startsWith("a rather"), "the right arrow goes on among folders")
press.call("left")
press.call("left")
press.call("enter")
must.call(files.dir == "/home/many", "Enter opens a folder")
show.call(80, 30)
for (i in 0...12) press.call("down")
must.call(files.selected.name == "file48.c", "down goes a row further")
press.call("pagedown")
press.call("end")
must.call(files.selected.name == "file99.c", "the end")
press.call("home")
Sys.at(1 + 16 * 2 + 3, 2 + 6 + 1)
press.call("click")
must.call(files.selected.name == "file6.c", "a click chooses")
press.call("doubleclick")
must.call(Sys.did == "/home/many/file6.c", "a double-click opens")
press.call("g")
Sys.at(5, 12)
press.call("click")
must.call(files.selected.name == "file10.c", "a click in the list")
press.call("backspace")
press.call("backspace")
must.call(files.dir == "", "back to the drives")
draw.call(140, 30)
Sys.at(10, 13)
press.call("doubleclick")
must.call(files.dir == "/usb/STICK", "a double-click opens a drive")
press.call("backspace")
Sys.at(10, 13)
press.call("rightclick")
must.call(Popup.items.count == 3, "a USB drive can be ejected")
Sys.at(80, 4)
press.call("doubleclick")
must.call(files.dir == "", "a disk that is not open says how, and the page stays")
press.call("left")
press.call("up")
press.call("enter")
must.call(files.dir == "/home", "left and up go to the box of the first disk")
press.call("backspace")
press.call("h")
must.call(files.dir == "/home", "and the keys go on")
for (w in [40, 60, 72, 100, 101, 124, 154]) for (h in [8, 12, 20, 36, 46]) {
  files.toStart()
  draw.call(w, h)
  files.open("/home/many")
  draw.call(w, h)
  press.call("end")
  press.call("g")
  press.call("end")
  press.call("home")
  press.call("g")
}
System.print("ok every size")
System.print("ALL OK")
