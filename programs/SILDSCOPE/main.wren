// SILDSCOPE: what is running, how busy the processor is, and a way to stop programs
import "silden" for Screen, Sys, Color, Text, Tabs, Timer, Rect

class Sildscope {
  construct new() {
    _list = []
    _past = {}
    _top = 0
    _sort = 0
    _threads = []
  }
  static sorts { ["CPU", "MEMORY", "TIME", "NAME", "ID"] }

  tick() {
    if (Sys.tab == "SILDSCOPE") look()
  }
  look() {
    _threads = Sys.threads
    var l = Sys.processes
    var past = {}
    for (p in l) {
      var h = _past[p.id] || []
      h.add(p.cpu)
      if (h.count > 40) h.removeAt(0)
      past[p.id] = h
    }
    _past = past
    l.sort {|a, b|
      var x = key_(a)
      var y = key_(b)
      return x == y ? a.id < b.id : x < y
    }
    _list = l
    if (_id == null || at_ < 0) _id = l[0].id
  }
  // what is small comes first
  key_(p) {
    if (_sort == 3) return name_(p.name)
    return _sort == 0 ? -p.cpu : (_sort == 1 ? -p.memory : (_sort == 2 ? -p.time : p.id))
  }
  // the first letters as a number, capitals and small ones alike
  name_(s) {
    var n = 0
    var b = s.bytes
    for (i in 0...6) {
      var c = i < b.count ? b[i] : 0
      n = n * 256 + (c >= 65 && c <= 90 ? c + 32 : c)
    }
    return n
  }
  at_ {
    for (i in 0..._list.count) if (_list[i].id == _id) return i
    return -1
  }
  chosen { at_ < 0 ? null : _list[at_] }

  static color(part) { part > 85 ? Color.bad : (part > 50 ? Color.gw : Color.ok) }
  // "MEM [||||||      812 / 15872 MB]"
  meter(x, y, w, name, percent, words) {
    var room = w - name.count - 3
    if (room < 4) return
    var on = (room * percent / 100 + 0.5).floor.max(0).min(room)
    var end = room - words.count
    x = Screen.text(x, y, Color.pc, name + Color.ink(Color.sub) + " [")
    for (i in 0...room) {
      var c = i >= end && end >= 0 ? words.toList[i - end] : (i < on ? "|" : " ")
      Screen.put(x + i, y, c, i >= end ? Color.text : Sildscope.color(percent), Color.back)
    }
    Screen.text(x + room, y, Color.sub, "]")
  }
  static time(ms) {
    var s = (ms / 1000).floor
    return s < 3600 ? "%((s / 60).floor):%(Text.two(s % 60)).%((ms / 100).floor % 10)" : "%((s / 3600).floor) h %(Text.two((s / 60).floor % 60))"
  }
  static size(b) { b == 0 ? "" : (b < 1048576 ? "%((b / 1024).round) KB" : "%((b / 1048576).round) MB") }

  draw(v) {
    Screen.clear(v)
    if (_list.count == 0) look()
    var x = v.x + 1
    var w = v.w - 2
    var y = v.y
    // a meter for each thread, in columns
    var n = _threads.count
    var across = ((n / 4).ceil.max(2)).min((w / 24).floor.max(1))
    var rows = (n / across).ceil
    var cw = ((w + 2) / across).floor - 2
    for (i in 0...n) meter(x + (i / rows).floor * (cw + 2), y + i % rows, cw, Text.right(i, 2), _threads[i][1], "%(_threads[i][1])\%")
    y = y + rows + 1
    var mb = 1048576
    var half = ((w - 2) / 2).floor
    meter(x, y, half, "MEM ", Sys.memTotal > 0 ? Sys.memUsed * 100 / Sys.memTotal : 0, "%((Sys.memUsed / mb).floor) / %((Sys.memTotal / mb).floor) MB")
    var used = Sys.diskTotal - Sys.diskFree
    meter(x + half + 2, y, half, "DISK", Sys.diskTotal > 0 ? used * 100 / Sys.diskTotal : 0, "%((used / mb).floor) / %((Sys.diskTotal / mb).floor) MB")
    y = y + 1
    var up = (Sys.ticks / 1000).floor
    var heat = Sys.temperature
    var parts = ["%(_list.count) running, %(_list.count {|p| p.kind == "program" }) of them programs", "%(Sys.cpusBusy) of %(n) threads busy", "up %((up / 3600).floor):%(Text.two((up / 60).floor % 60)):%(Text.two(up % 60))"]
    if (heat != null) parts.add("%(heat)°C")
    var px = x
    for (p in parts) {
      if (px > x && px + p.count > v.right) {
        px = x
        y = y + 1
      }
      px = Screen.text(px, y, Color.sub, p) + 3
    }
    y = y + 2

    // the table; history when there is room for it
    var past = w >= 78 ? (w - 66).min(40) : 0
    var name = (w - 47 - (past > 0 ? past + 1 : 0)).max(8)
    var mark = Fn.new {|i, s| Color.ink(_sort == i ? Color.hi : Color.sub) + s }
    _heads = y
    Screen.text(x, y, Color.sub, mark.call(4, "  ID ") + mark.call(3, Text.left("NAME", name)) + Color.ink(Color.sub) + " KIND       " + mark.call(0, "   CPU ") + mark.call(1, "   MEMORY ") + mark.call(2, "      TIME") + Color.ink(Color.sub) + (past > 0 ? "  THE LAST %(past) s" : ""))
    y = y + 1
    var h = v.bottom - 2 - y
    _r = Rect.new(x, y, w, h.max(1))
    _top = _top.min((_list.count - _r.h).max(0)).max(0)
    if (h > 0) {
      Screen.scrollBegin(_r.x, _r.y, _r.w, _r.h, _top, _list.count)
      for (i in (_top - 1).max(0)..._list.count.min(_top + _r.h + 1)) {
        var p = _list[i]
        var ly = _r.y + i - _top
        var on = p.id == _id
        var back = on ? Color.node : Color.back
        if (on) Screen.fill(_r.x, ly, _r.w, 1, " ", Color.text, back)
        var c = p.kind == "program" || p.kind == "linux" ? Color.hi : Color.text
        var end = Screen.text(x, ly, Color.sub, back, Text.right(p.id, 4) + " " + Color.ink(c) + Text.left(p.name, name) + " " + Color.ink(Color.sub) + Text.left(p.kind, 11) + Color.ink(p.cpu > 0 ? Sildscope.color(p.cpu) : Color.sub) + Text.right("%((p.cpu * 10).round / 10)", 5) + "\% " + Color.ink(Color.text) + Text.right(Sildscope.size(p.memory), 9) + " " + Text.right(Sildscope.time(p.time), 10)) + 2
        if (past > 0) {
          var l = _past[p.id] || []
          var levels = ["▁", "▂", "▃", "▄", "▅", "▆", "▇", "█"]
          for (j in 0...l.count.min(past)) {
            var a = l[l.count - 1 - j]
            if (a > 0) Screen.put(end + past - 1 - j, ly, levels[(a / 12.5).floor.min(7)], Sildscope.color(a), back)
          }
        }
      }
      Screen.scrollEnd()
    }
    if (_ask != null) {
      Screen.text(x, v.bottom - 1, Color.bad, "Stop %(_ask.name)? Y stops it, any other key leaves it.")
    } else {
      var keys = [["↑↓", "choose"], ["K", "stop it"], ["Enter", "open it"], ["C", "CPU"], ["M", "memory"], ["T", "time"], ["N", "name"], ["I", "ID"], ["Q", "quit"]]
      Screen.text(x, v.bottom - 1, Color.sub, keys.map {|p| Color.ink(Color.hi) + p[0] + Color.ink(Color.sub) + " " + p[1] }.join("  "))
    }
  }
  choose_(i) {
    if (_list.count == 0) return
    i = i.max(0).min(_list.count - 1)
    _id = _list[i].id
    if (_r == null) return
    var to = i < _top ? i : (i >= _top + _r.h ? i - _r.h + 1 : _top)
    if (to != _top && !Screen.scrollTo(to)) _top = to
  }
  key(k) {
    if (_ask != null) {
      if (k.isMouse) return true
      if (k.char == "y" || k.char == "Y") Sys.run("pkill %(_ask.id)")
      _ask = null
      look()
      return true
    }
    var c = k.ctrl || k.alt || !k.isChar ? "" : k.char
    var step = {"up": -1, "down": 1, "pageup": -10, "pagedown": 10, "home": -100000, "end": 100000}[k.name]
    if (step != null) {
      choose_(at_ + step)
    } else if (k.name == "wheelup" || k.name == "wheeldown") {
      _top = _top + (k.name == "wheelup" ? -1 : 1) * Sys.scrollLines
    } else if (k.name == "click" && _r != null) {
      var i = Sys.mouseY - _r.y + _top
      if (Sys.mouseY >= _r.y && Sys.mouseY < _r.bottom && i < _list.count) choose_(i)
    } else if (k.name == "delete" || (c != "" && "kK".contains(c))) {
      var p = chosen
      if (p == null) return true
      if (p.kind == "program" || p.kind == "linux") {
        _ask = p
      } else {
        Sys.status(Color.text, p.kind == "background" ? "That is work that %(p.name) has given to another thread" : "%(p.name) is a part of sildenOS and stays")
      }
    } else if (k.name == "enter" || k.name == "doubleclick") {
      var p = chosen
      if (p != null && p.kind == "program") Sys.run("programs open \"%(p.name)\"")
      if (p != null && p.kind == "linux") Sys.goTab("WEB")
    } else if (c != "" && "cmtniCMTNI".contains(c)) {
      _sort = {"c": 0, "m": 1, "t": 2, "n": 3, "i": 4, "C": 0, "M": 1, "T": 2, "N": 3, "I": 4}[c]
      _top = 0
      look()
    } else if (c != "" && "qQ".contains(c)) {
      Sys.run("pkill SILDSCOPE")
    } else {
      return false
    }
    return true
  }
}

var sildscope = Sildscope.new()
Tabs.add("SILDSCOPE", sildscope)
Timer.every(1000) { sildscope.tick() }
