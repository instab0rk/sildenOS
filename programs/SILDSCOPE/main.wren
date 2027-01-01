// SILDSCOPE: what is running, how busy the processor is, and a way to stop programs
import "silden" for Screen, Sys, Color, Text, Tabs, Timer, Rect

class Sildscope {
  construct new() {
    _list = []
    _past = {}
    _all = []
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
      var h = _past[Sildscope.who(p)] || []
      h.add(p.cpu)
      if (h.count > 60) h.removeAt(0)
      past[Sildscope.who(p)] = h
    }
    _past = past
    _all.add(total)
    if (_all.count > 300) _all.removeAt(0)
    l.sort {|a, b|
      var x = key_(a)
      var y = key_(b)
      return x == y ? a.id < b.id : x < y
    }
    _list = l
    if (_id == null || at_ < 0) _id = Sildscope.who(l[0])
  }
  // Firefox and Steam have the same number, so the name belongs to it
  static who(p) { "%(p.id) %(p.name)" }
  // the whole processor: all threads together are 100
  total {
    var n = 0
    for (t in _threads) n = n + t[1]
    return _threads.count == 0 ? 0 : n / _threads.count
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
    for (i in 0..._list.count) if (Sildscope.who(_list[i]) == _id) return i
    return -1
  }
  chosen { at_ < 0 ? null : _list[at_] }

  static color(part) { part > 85 ? Color.bad : (part > 50 ? Color.gw : Color.ok) }
  // "MEMORY      ███████────────────────   15%   4.8 of 31.3 GB": the value is right behind the bar, always at the same place
  meter(x, y, w, name, percent, words) {
    var room = (w - 12 - 7 - 30).min(60)
    if (room < 8) room = (w - 19).max(0)
    Screen.text(x, y, Color.pc, Text.left(name, 12))
    bar(x + 12, y, room, percent, Sildscope.color(percent))
    var at = Screen.text(x + 12 + room, y, Color.hi, Text.right("%(percent.round)\%", 5)) + 3
    if (words != "" && at < x + w) Screen.text(at, y, Color.sub, Text.cut(words, x + w - at))
  }
  // full cells, and the last one in eighths
  bar(x, y, room, percent, color) {
    var n = (room * 8 * percent / 100 + 0.5).floor.max(percent > 0 ? 1 : 0).min(room * 8)
    for (i in 0...room) {
      var part = n - i * 8
      if (part > 0) {
        Screen.put(x + i, y, part >= 8 ? "█" : Sildscope.across[part - 1], color, Color.back)
      } else {
        Screen.put(x + i, y, "─", Color.sub, Color.back)
      }
    }
  }
  static across { ["▏", "▎", "▍", "▌", "▋", "▊", "▉"] }
  static levels { ["▁", "▂", "▃", "▄", "▅", "▆", "▇", "█"] }
  // values over time, the newest at the right; the top is "most". Every value has its column, 0 is empty
  graph(x, y, w, h, l, most, color, back) {
    for (j in 0...w) {
      var at = l.count - w + j
      if (at >= 0) {
        var n = (l[at] * h * 8 / most + 0.5).floor.max(l[at] > 0 ? 1 : 0).min(h * 8)
        for (k in 0...h) {
          var part = n - k * 8
          if (part > 0) Screen.put(x + j, y + h - 1 - k, Sildscope.levels[part.min(8) - 1], color, back)
        }
      }
    }
  }
  static gb(b) { "%((b / 107374182.4).round / 10)" }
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
    // one bar for each thing, all on the same scale: a full bar is all there is
    var n = _threads.count
    var all = _all.count > 0 ? _all[-1] : total
    var heat = Sys.temperature
    meter(x, y, w, "PROCESSOR", all, "%(Sys.cpusBusy) of %(n) threads busy" + (heat == null ? "" : "   %(heat)°C"))
    y = y + 1
    meter(x, y, w, "MEMORY", Sys.memTotal > 0 ? Sys.memUsed * 100 / Sys.memTotal : 0, "%(Sildscope.gb(Sys.memUsed)) of %(Sildscope.gb(Sys.memTotal)) GB")
    y = y + 1
    var used = Sys.diskTotal - Sys.diskFree
    meter(x, y, w, "DISK", Sys.diskTotal > 0 ? used * 100 / Sys.diskTotal : 0, "%(Sildscope.gb(used)) of %(Sildscope.gb(Sys.diskTotal)) GB full")
    y = y + 1
    // the graphics card: NVIDIA's driver knows it, and has to run for that
    var gpu = Fiber.new { Sys.graphics }.try()           // try: a kernel before 2.25 does not know it
    if (gpu is List) {
      if (gpu[1] < 0) {
        Screen.text(x, y, Color.pc, Text.cut("GRAPHICS    " + Color.ink(Color.sub) + gpu[0] + ": no values, its driver is not running", w))
      } else {
        var say = ["%(gpu[1])°C"]
        if (gpu[2] >= 0) say.add("%(gpu[2]) W")
        if (gpu[4] >= 0) say.add("fan %(gpu[4])\%")
        if (gpu[3] >= 0) {
          meter(x, y, w, "GRAPHICS", gpu[3], say.join("   "))
        } else {
          Screen.text(x, y, Color.pc, Text.cut("GRAPHICS    " + Color.ink(Color.text) + say.join("   "), w))
        }
      }
      y = y + 1
    }
    var tall = v.h >= 30
    // the processor over time
    if (tall) {
      var gw = (w - 12).min(_all.count > 0 ? 300 : 0)
      y = y + 1
      Screen.text(x, y, Color.pc, "LAST %(gw < 60 ? "%(gw) s" : "%((gw / 60).floor) min")")
      Screen.text(x, y + 1, Color.sub, "top: 100\%")
      graph(x + 12, y, gw, 4, _all, 100, Sildscope.color(all), Color.back)
      y = y + 4
    }
    // each thread: a bar of its own, in columns; a low window leaves them out, the list comes first
    var across = (w / 26).floor.max(1).min(8)
    while (across > 1 && n % across != 0) across = across - 1
    var rows = (n / across).ceil
    var cw = (w / across).floor
    var room = v.bottom - y - rows - 2 >= 8
    if (room) Screen.text(x, y + 1, Color.pc, "THREADS")
    if (room) y = y + 2
    for (i in 0...(room ? n : 0)) {
      var tx = x + (i / rows).floor * cw
      var load = _threads[i][1]
      Screen.text(tx, y + i % rows, Color.sub, Text.right(i, 2))
      bar(tx + 3, y + i % rows, (cw - 11).max(1), load, Sildscope.color(load))
      Screen.text(tx + 3 + (cw - 11).max(1), y + i % rows, load > 0 ? Color.text : Color.sub, Text.right("%(load)\%", 5))
    }
    y = y + (room ? rows : 0) + 1
    var up = (Sys.ticks / 1000).floor
    var card = Sys.card                                  // null without one that says it
    if (v.bottom - y >= 6) Screen.text(x, y, Color.sub, Text.cut("%(_list.count) running, %(_list.count {|p| p.kind == "program" || p.kind == "linux" }) of them programs   up %((up / 3600).floor):%(Text.two((up / 60).floor % 60)):%(Text.two(up % 60))" + (card == null ? "" : "   %(card[1])") + "   in the list, 100\% is one thread", w))
    if (v.bottom - y >= 6) y = y + 2

    // the table; history when there is room for it
    var past = w >= 78 ? (w - 66).min(60) : 0
    var name = (w - 47 - (past > 0 ? past + 2 : 0)).max(8).min(34)
    // all graphs of the table have one scale, and it is written above them
    var most = 0
    for (l in _past.values) for (a in l) if (a > most) most = a
    most = most <= 10 ? 10 : (most <= 25 ? 25 : (most / 50).ceil * 50)
    var mark = Fn.new {|i, s| Color.ink(_sort == i ? Color.hi : Color.sub) + s }
    _heads = y
    if (y < v.bottom - 1) Screen.text(x, y, Color.sub, mark.call(4, "  ID ") + mark.call(3, Text.left("NAME", name)) + Color.ink(Color.sub) + " KIND       " + mark.call(0, "   CPU ") + mark.call(1, "   MEMORY ") + mark.call(2, "      TIME") + Color.ink(Color.sub) + (past > 0 ? "  " + Text.cut("LAST %(past) s, TOP = %(most)\%", past) : ""))
    y = y + 1
    var h = v.bottom - 2 - y
    _r = Rect.new(x, y, w, h.max(1))
    _top = _top.min((_list.count - _r.h).max(0)).max(0)
    if (h > 0) {
      Screen.scrollBegin(_r.x, _r.y, _r.w, _r.h, _top, _list.count)
      for (i in (_top - 1).max(0)..._list.count.min(_top + _r.h + 1)) {
        var p = _list[i]
        var ly = _r.y + i - _top
        var on = Sildscope.who(p) == _id
        var back = on ? Color.node : Color.back
        if (on) Screen.fill(_r.x, ly, _r.w, 1, " ", Color.text, back)
        var c = p.kind == "program" || p.kind == "linux" ? Color.hi : Color.text
        var end = Screen.text(x, ly, Color.sub, back, Text.right(p.id, 4) + " " + Color.ink(c) + Text.left(p.name, name) + " " + Color.ink(Color.sub) + Text.left(p.kind, 11) + Color.ink(p.cpu > 0 ? Sildscope.color(p.cpu) : Color.sub) + Text.right("%((p.cpu * 10).round / 10)", 5) + "\% " + Color.ink(Color.text) + Text.right(Sildscope.size(p.memory), 9) + " " + Text.right(Sildscope.time(p.time), 10)) + 2
        if (past > 0) {
          graph(end, ly, past, 1, _past[Sildscope.who(p)] || [], most, Color.ok, back)
        }
      }
      Screen.scrollEnd()
    }
    if (_ask != null) {
      Screen.text(x, v.bottom - 1, Color.bad, "Stop %(_ask.name)? Y stops it, any other key leaves it.")
    } else {
      var keys = [["↑↓", "choose"], ["K", "stop it"], ["Enter", "open it"], ["C", "CPU"], ["M", "memory"], ["T", "time"], ["N", "name"], ["I", "ID"], ["Q", "quit"]]
      var kx = x
      for (p in keys) if (kx + p[0].count + p[1].count + 1 <= x + w) kx = Screen.text(kx, v.bottom - 1, Color.hi, p[0] + Color.ink(Color.sub) + " " + p[1]) + 2
    }
  }
  choose_(i) {
    if (_list.count == 0) return
    i = i.max(0).min(_list.count - 1)
    _id = Sildscope.who(_list[i])
    if (_r == null) return
    var to = i < _top ? i : (i >= _top + _r.h ? i - _r.h + 1 : _top)
    if (to != _top && !Screen.scrollTo(to)) _top = to
  }
  key(k) {
    if (_ask != null) {
      if (k.isMouse) return true
      if (k.char == "y" || k.char == "Y") Sys.run("pkill " + (_ask.kind == "linux" ? _ask.name.split(" ")[0] : "%(_ask.id)"))      // Firefox, Steam and Discord share a number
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
