// PROGRAMS tab: what is in /home/programs. A program is a folder with a main.wren (or main.py, main.js, main.lua, main.c); its first line says what it does.
// The small ones in built-in are single files, started by their name in the terminal; they are listed in one line.
import "silden" for Screen, Sys, Color, Text, File, Tabs, Programs

class ProgramsTab {
  construct new() {
    _at = 0
    _list = []
    _builtin = []
    _checked = null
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
  load() {
    _checked = Sys.ticks
    var t = File.read("/system/programs.cfg")
    _boot = t == null ? [] : t.split("\n")
    var l = File.list("/home/programs")
    _list = []
    var b = File.list("/home/programs/built-in")
    _builtin = b == null ? [] : b.where {|e| !e.isDir }.map {|e| e.name.split(".")[0] }.toList
    if (l == null) return
    for (e in l) {
      var main = e.isDir ? main(e.name) : null
      if (main) {
        var t = File.read(main, 200)
        var line = t.split("\n")[0].replace("\r", "")
        _list.add([e.name, ProgramsTab.plain(line).replace(e.name + ": ", "")])
      }
    }
  }
  draw(v) {
    if (_checked == null || Sys.ticks - _checked > 3000) load()
    Screen.clear(v)
    var running = Programs.running
    Screen.text(v.x + 2, v.y + 1, Color.sub, "/home/programs")
    _at = _at.min(_list.count - 1).max(0)
    for (i in 0..._list.count) {
      var y = v.y + 3 + i
      if (y >= v.bottom - 3) break
      var on = i == _at
      if (on) Screen.fill(v.x + 1, y, v.w - 2, 1, " ", Color.text, Color.node)
      var runs = running.contains(_list[i][0])
      Screen.text(v.x + 2, y, runs ? Color.ok : Color.hi, on ? Color.node : Color.back, (runs ? "● " : "  ") + Text.left(_list[i][0], 20) + Color.ink(Color.text) + (_boot.contains(_list[i][0]) ? Color.ink(Color.gw) + "[starts with the PC] " + Color.ink(Color.text) : "") + Text.cut(_list[i][1], v.w - (_boot.contains(_list[i][0]) ? 49 : 28)))
    }
    if (_list.count == 0) Screen.text(v.x + 2, v.y + 3, Color.text, "No programs yet.  programs new <name>  in the terminal makes one, in the language you like.")
    if (_builtin.count > 0) Screen.text(v.x + 2, v.bottom - 3, Color.sub, "Built-in, by name in the terminal:  " + Color.ink(Color.hi) + _builtin.join("  "))
    var k = [["Enter", "open"], ["X", "stop"], ["B", "start with the PC"], ["E", "edit"]]
    Screen.text(v.x + 2, v.bottom - 1, Color.sub, k.map {|p| Color.ink(Color.hi) + p[0] + Color.ink(Color.sub) + " " + p[1] }.join("   "))
  }
  key(k) {
    if (_list.count == 0) return false
    var name = _list[_at][0]
    if (k.name == "up" || k.name == "wheelup") {
      _at = (_at - 1).max(0)
    } else if (k.name == "down" || k.name == "wheeldown") {
      _at = (_at + 1).min(_list.count - 1)
    } else if (k.name == "click" || k.name == "doubleclick") {
      var i = Sys.mouseY - Screen.view.y - 3
      if (i < 0 || i >= _list.count) return true
      var again = k.name == "doubleclick" || (Sys.touch && i == _at)
      _at = i
      if (again) Sys.run("programs open \"%(_list[i][0])\"")
    } else if (k.name == "enter") {
      Sys.run("programs open \"%(name)\"")
    } else if (k.char == "x") {
      Sys.run("programs stop \"%(name)\"")
    } else if (k.char == "b") {
      var t = File.read("/system/programs.cfg")
      var on = t != null && t.split("\n").contains(name)
      Sys.run("programs boot \"%(name)\" %(on ? "off" : "on")")
      _checked = null
      Sys.status(Color.text, name + (on ? " does not start with the PC any more" : " starts with the PC from now on"))
    } else if (k.char == "e") {
      Sys.edit(main(name))
    } else {
      return false
    }
    return true
  }
}

Tabs.add("PROGRAMS", ProgramsTab.new())
