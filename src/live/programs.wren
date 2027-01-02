// PROGRAMS tab: Firefox, Steam, Discord, games and programs for Linux (src/kernel/apps.c), and what is in /home/programs. A program is a folder with a main.wren (or main.py, main.js, main.lua, main.c); its first line says what it does.
// The small ones in built-in are single files, started by their name in the terminal; they are listed in one line.
import "silden" for Screen, Sys, Color, Text, Rect, File, Tabs, Programs, Later, Setting

class ProgramsTab {
  construct new() {
    _at = 0
    _list = []
    _rows = []
    _builtin = []
    _boot = []
    _checked = null
    _top = 0
    _h = 1
    _free = false
    _ask = null
  }
  // the file a program starts with
  main(name) {
    for (x in ["wren", "py", "js", "lua", "c"]) {
      var p = "/home/programs/%(name)/main.%(x)"
      if (File.exists(p) == 1) return p
    }
    return null
  }
  // a first line without what makes it a note
  static plain(line) { line.trimStart("/#-* ").trim() }
  // _list: [what the commands call it, its name, what it does, its kind, it runs]; _rows: the same with headings between, which are text
  load() {
    _checked = Sys.ticks
    if (!Programs.scanned) Programs.scan()
    var t = File.read("/system/programs.cfg")
    _boot = t == null ? [] : t.split("\n")
    var b = File.list("/home/programs/built-in")
    _builtin = b == null ? [] : b.where {|e| !e.isDir }.map {|e| e.name.split(".")[0] }.toList
    var apps = Programs.apps
    var running = Programs.running
    _list = []
    _rows = []
    section("PROGRAMS", apps.where {|a| a[2] == "program" }.map {|a| [a[0], a[1], { "firefox": "the browser", "steam": "games from Valve", "discord": "chat and calls" }[a[0]], a[2], a[3]] }.toList)
    var own = []
    for (e in File.list("/home/programs") || []) {
      var main = e.isDir ? main(e.name) : null
      if (main) own.add(["own:" + e.name, e.name, ProgramsTab.plain(File.read(main, 200).split("\n")[0].replace("\r", "")).replace(e.name + ": ", ""), "own", running.contains(e.name)])
    }
    section("IN /home/programs", own)
    section("FOR LINUX", apps.where {|a| a[2] == "linux program" }.map {|a| [a[0], a[1], a[0][5..-1], a[2], a[3]] }.toList)
    section("GAMES IN STEAM", apps.where {|a| a[2].startsWith("game") }.map {|a| [a[0], a[1], a[2] == "game away" ? "on another drive" : "on this disk", a[2], a[3]] }.toList)
  }
  section(name, l) {
    if (l.count == 0) return
    if (_rows.count > 0) _rows.add("")
    _rows.add(name)
    for (x in l) {
      _list.add(x)
      _rows.add(x)
    }
  }
  draw(v) {
    if (_checked == null || Sys.ticks - _checked > 3000) load()
    Screen.clear(v)
    _at = _at.min(_list.count - 1).max(0)
    _h = (v.h - 5).max(1)
    var sel = _list.count > 0 ? _rows.indexOf(_list[_at]) : 0
    if (!_free) {                                     // the chosen one stays in sight; the wheel may leave it
      if (sel < _top + 1) _top = sel - 1
      if (sel >= _top + _h) _top = sel - _h + 1
    }
    _top = _top.min(_rows.count - _h).max(0)
    for (i in 0..._h) {
      if (_top + i >= _rows.count) break
      var x = _rows[_top + i]
      var y = v.y + 1 + i
      if (x is String) {
        Screen.text(v.x + 2, y, Color.sub, x)
        continue
      }
      var on = _top + i == sel
      var back = on ? Color.node : Color.back
      if (on) Screen.fill(v.x + 1, y, v.w - 2, 1, " ", Color.text, back)
      var boot = x[3] == "own" ? _boot.contains(x[1]) : x[3] == "program" && Setting.on(x[0] + "-boot")
      Screen.text(v.x + 2, y, x[4] ? Color.ok : Color.hi, back, (x[4] ? "● " : "  ") + Text.left(Text.cut(x[1], 40.min(v.w - 8).max(1)), 42.min(v.w - 6).max(1)) + (v.w < 60 ? "" : (boot ? Color.ink(Color.gw) + "with the PC  " : "") + Color.ink(Color.text) + Text.cut(x[2], (v.w - 50 - (boot ? 13 : 0)).max(1))))
    }
    if (_list.count == 0) Screen.text(v.x + 2, v.y + 3, Color.text, "No programs yet.  programs new <name>  in the terminal makes one, in the language you like.")
    if (_builtin.count > 0) Screen.text(v.x + 2, v.bottom - 3, Color.sub, Text.cut("Built-in, by name in the terminal:  " + _builtin.join("  "), v.w - 4))
    var k = [["Enter", "open"], ["X", "stop"], ["U", "uninstall"], ["S", "look for programs"]]
    if (_list.count > 0 && (_list[_at][3] == "own" || _list[_at][3] == "program")) k.add(["B", "start with the PC"])
    if (_list.count > 0 && _list[_at][3] == "own") k.add(["E", "edit"])
    Screen.text(v.x + 2, v.bottom - 1, Color.sub, k.map {|p| Color.ink(Color.hi) + p[0] + Color.ink(Color.sub) + " " + p[1] }.join("   "))
    if (_ask != null) question(v)
  }
  // what goes with it
  static goes(x) {
    if (x[0] == "steam") return "Its games on this disk, their saved games and the sign-in go too, for good."
    if (x[0] == "discord") return "Its settings and the sign-in go too, for good."
    if (x[0] == "firefox") return "Bookmarks, passwords and settings go too, for good."
    if (x[3] == "game") return "Steam opens and asks once more."
    return "It goes to the trash, where you can get it back."
  }
  question(v) {
    var ask = "Are you sure you want to uninstall %(Text.cut(_ask[1], 40))?"
    var more = ProgramsTab.goes(_ask)
    var w = (ask.count.max(more.count) + 6).min(v.w)
    var r = Rect.new(v.x + ((v.w - w) / 2).floor, v.y + ((v.h - 7) / 2).floor.max(0), w, 7)
    Screen.fill(r.x, r.y, r.w, r.h, " ", Color.text, Color.node)
    Screen.box(r.x, r.y, r.w, r.h, Color.bad, Color.node, "UNINSTALL")
    Screen.text(r.x + 3, r.y + 2, Color.hi, Color.node, Text.cut(ask, w - 4))
    Screen.text(r.x + 3, r.y + 3, Color.text, Color.node, Text.cut(more, w - 4))
    Screen.text(r.x + 3, r.y + 5, Color.bad, Color.node, "[ Y  uninstall ]")
    Screen.text(r.x + 22, r.y + 5, Color.hi, Color.node, "[ N  keep it ]")
    Screen.hotspot(r.x + 3, r.y + 5, 16, 1, "y")
    Screen.hotspot(r.x + 22, r.y + 5, 14, 1, "n")
  }
  open(x) {
    if (x[3] == "own") Sys.run("programs open \"%(x[1])\"") else Later.run("programs start \"%(x[0])\"")
  }
  stop(x) {
    if (x[3] == "own") {
      Sys.run("programs stop \"%(x[1])\"")
    } else if (!x[4]) {
      Sys.status(Color.sub, "%(x[1]) is not running")
    } else {
      Later.run((x[0] == "firefox" ? "browser" : x[0]) + " close")
    }
  }
  uninstall(x) {
    if (x[3] == "game away") {
      Sys.status(Color.gw, "%(x[1]) lies on another drive, which sildenOS only reads. Uninstall it where it was installed")
    } else if (x[3] == "program" && x[4]) {
      Sys.status(Color.gw, "%(x[1]) is running: X quits it, then it can be uninstalled")
    } else {
      _ask = x
    }
  }
  key(k) {
    if (_ask != null) {                               // only Y, or a click on it, uninstalls
      if (k.isMouse) return true
      var x = _ask
      _ask = null
      if (k.char == "y" || k.char == "Y") {
        Sys.log("programs: %(x[1]) is to be uninstalled")
        Setting.change("programs uninstall \"%(x[0])\" yes", x[3] == "game" ? "Steam is asked to uninstall %(x[1])" : "%(x[1]) is uninstalled")
        _checked = null
      }
      return true
    }
    if (k.char == "s") {
      var n = Programs.scan()
      _checked = null
      Sys.status(Color.text, "%(n) programs and games found, besides those in /home/programs")
      return true
    }
    if (_list.count == 0) return false
    var x = _list[_at]
    var wheel = k.name == "wheelup" || k.name == "wheeldown"
    if (!wheel) _free = false
    if (wheel) {
      _free = true
      _top = _top + (k.name == "wheelup" ? -1 : 1) * Sys.scrollLines
    } else if (k.name == "up") {
      _at = (_at - 1).max(0)
    } else if (k.name == "down") {
      _at = (_at + 1).min(_list.count - 1)
    } else if (k.name == "pageup" || k.name == "pagedown") {
      _at = (_at + (k.name == "pageup" ? -10 : 10)).max(0).min(_list.count - 1)
    } else if (k.name == "click" || k.name == "doubleclick") {
      var i = Sys.mouseY - Screen.view.y - 1 + _top
      _free = true
      if (Sys.mouseY - Screen.view.y - 1 >= _h || i < _top || i >= _rows.count || _rows[i] is String) return true
      i = _list.indexOf(_rows[i])
      var again = k.name == "doubleclick" || (Sys.touch && i == _at)
      _at = i
      if (again) open(_list[i])
    } else if (k.name == "enter") {
      open(x)
    } else if (k.char == "x") {
      stop(x)
    } else if (k.char == "u" || k.name == "delete") {
      uninstall(x)
    } else if (k.char == "b" && x[3] == "program") {
      var on = Setting.on(x[0] + "-boot")
      Setting.change("programs boot %(x[0]) %(on ? "off" : "on")", x[1] + (on ? " does not start with the PC any more" : " starts with the PC from now on"))
      _checked = null
    } else if (k.char == "b" && x[3] == "own") {
      var t = File.read("/system/programs.cfg")
      var on = t != null && t.split("\n").contains(x[1])
      Sys.run("programs boot \"%(x[1])\" %(on ? "off" : "on")")
      _checked = null
      Sys.status(Color.text, x[1] + (on ? " does not start with the PC any more" : " starts with the PC from now on"))
    } else if (k.char == "e" && x[3] == "own") {
      Sys.edit(main(x[1]))
    } else {
      return false
    }
    return true
  }
}

Tabs.add("PROGRAMS", ProgramsTab.new())
