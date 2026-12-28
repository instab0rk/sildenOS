// The search window (Start+Space). It finds programs, the places of sildenOS (files, editor, Firefox ...), and files and folders in /home and /src by
// their names. The kernel goes through the folders in the background and finds the files (src/kernel/windows.c); the rest is here.
import "silden" for Screen, Sys, Color, Text, File, Programs, Search, Setting, Windows, Window, Input, Later

class Hit {
  construct new(kind, rank, name, note, open) {
    _kind = kind
    _rank = rank
    _name = name
    _note = note
    _open = open
  }
  kind { _kind }                                      // "place", "program", "small", "file" or "folder"
  rank { _rank }
  name { _name }
  note { _note }
  open() { _open.call() }
}

class SearchWindow is Window {
  construct new() {
    super()
    _input = Input.new(150)
    // found only when something is typed: [name, how it is opened with keys, what opens it]
    _more = [
      ["POWER OFF", "Start+P", Fn.new { Windows.open("power") }], ["SLEEP", "Start+P", Fn.new { Windows.open("power") }], ["RESTART", "Start+P", Fn.new { Windows.open("power") }], ["LOCK", "Start+P", Fn.new { Windows.open("power") }],
      ["SCREENSHOT", "Start+S", Fn.new { Later.run("screenshot area") }], ["DRAW ON THE SCREEN", "Start+Shift+D", Fn.new { Later.run("draw") }],
      ["QUICK SETTINGS", "Start+A", Fn.new { Windows.open("quick") }], ["CALENDAR", "Start+C", Fn.new { Windows.open("calendar") }],
      ["SCREENS AND MONITOR", "Start+Shift+M", Fn.new { Windows.open("screens") }], ["BLUETOOTH", "Start+K", Fn.new { Windows.open("bluetooth") }]]
  }
  open(text) {
    _input.text = text
    _sel = 0
    _programs = Programs.names
    _running = Programs.running
    _small = []
    var l = File.list("/home/programs/built-in")
    if (l != null) {
      for (e in l) {
        var dot = e.name.indexOf(".")
        if (!e.isDir && dot > 0) _small.add(e.name[0...dot])
      }
    }
    Search.look()
  }

  // everything that fits, the best first
  find() {
    var q = _input.text
    var typed = q.trim() != ""
    var hits = []
    for (n in _programs) {
      var r = Search.fits(q, n)
      if (r >= 0) hits.add(Hit.new("program", r * 10, n, _running.contains(n) ? "program, running" : "program", Fn.new { Later.run("programs open \"%(n)\"") }))
    }
    var f = 0
    for (tab in Sys.tabs) {
      f = f + 1
      var n = tab == "WEB" ? (Sys.firefoxTab ? "FIREFOX" : "SILDENWEB") : (tab == "TERMINAL" ? "TERMINALS" : tab)
      if (_programs.any {|p| Text.lower(p) == Text.lower(tab) }) continue
      var r = Search.fits(q, n)
      var o = Search.fits(q, tab)
      if (r < 0 || (o >= 0 && o < r)) r = o
      if (r >= 0) hits.add(Hit.new("place", r * 10 + 1, n, "F%(f)", tab == "WEB" ? Fn.new { Sys.openFirefox() } : Fn.new { Sys.goTab(tab) }))
    }
    var s = Search.fits(q, "SETTINGS")
    if (s >= 0) hits.add(Hit.new("place", s * 10 + 1, "SETTINGS", "in SYSTEM", Fn.new { Later.run("settings") }))
    if (typed) {
      for (m in _more) {
        var r = Search.fits(q, m[0])
        if (r >= 0 && r < 3) hits.add(Hit.new("place", r * 10 + 3, m[0], m[1], m[2]))
      }
    }
    for (n in _small) {
      var r = Search.fits(q, n)
      if (r >= 0) hits.add(Hit.new("small", r * 10 + 2, n, "small program", Fn.new { Later.show(n) }))
    }
    if (typed) {
      for (p in Search.files(q, 16)) {
        var path = p[0]
        var dir = path.endsWith("/")
        hits.add(Hit.new(dir ? "folder" : "file", p[2], path, [path[p[1]..-1], p[1] > 1 ? path[0...p[1] - 1] : "/"], Fn.new { Later.run("open \"%(dir ? path[0...-1] : path)\"") }))
      }
    }
    // the same rank: in the order in which they came
    var n = 0
    var order = hits.map {|h|
      n = n + 1
      return [h.rank * 1000 + n, h]
    }.toList
    return order.sort {|a, b| a[0] < b[0] }.map {|x| x[1] }.toList
  }

  draw(view) {
    var node = Color.node
    var w = Screen.cols < 96 ? Screen.cols - 6 : 90
    _hits = find()
    _hits = _hits.take((Screen.rows - 9).min(16)).toList
    _sel = _sel.min(_hits.count - 1).max(0)
    var r = frame((Screen.cols - w) / 2, Screen.rows > 36 ? Screen.rows / 5 : 2, w, _hits.count.max(1) + 6, "SEARCH")
    var x = r.x + 2
    var y = r.y + 1
    var wide = w - 4
    var e = Screen.text(x, y, Color.hi, node, "> " + Text.tail(_input.text, wide - 4))
    if (_input.text == "") Screen.text(x + 3, y, Color.sub, node, "programs and files")
    if (Sys.cursorShown) Screen.put(e, y, "█", Color.hi, node)
    Screen.fill(r.x + 1, y + 1, w - 2, 1, "─", Color.line, node)
    for (i in 0..._hits.count) {
      var h = _hits[i]
      var on = i == _sel
      var bg = on ? Color.input : node
      var file = h.kind == "file" || h.kind == "folder"
      var name = file ? h.note[0] : h.name
      var note = file ? h.note[1] : h.note
      var most = (wide / 2).floor
      if (note.count > most) note = "..." + Text.tail(note, most - 3)
      Screen.fill(r.x + 1, y + 2 + i, w - 2, 1, " ", Color.text, bg)
      Screen.text(x, y + 2 + i, on ? Color.hi : (h.kind == "folder" ? Color.pc : (file ? Color.text : Color.gw)), bg, (on ? "> " : "  ") + Text.cut(name, wide - note.count - 4))
      Screen.text(x + wide - note.count, y + 2 + i, Color.sub, bg, note)
    }
    if (_hits.count == 0) Screen.text(x + 2, y + 2, Color.sub, node, Search.busy ? "Looking ..." : "Nothing has that name")
    Screen.text(x, r.bottom - 2, Color.sub, node, "Enter opens  ↑↓ choose  Esc closes" + (Search.busy && _input.text != "" ? "     still going through the folders ..." : ""))
  }

  pick(i) {
    if (i < 0 || i >= _hits.count) return
    var h = _hits[i]
    Windows.close()
    Sys.log("search: opens %(h.name)")
    h.open()
  }
  key(k) {
    if (k.name == "click" || k.name == "doubleclick") {
      if (!hit) return false
      pick(Sys.mouseY - rect.y - 3)
    } else if (k.name == "up" || k.name == "wheelup") {
      _sel = (_sel - 1).max(0)
    } else if (k.name == "down" || k.name == "wheeldown" || k.name == "tab") {
      _sel = (_sel + 1).min(_hits.count - 1).max(0)
    } else if (k.name == "enter") {
      _hits = find()                                  // keys may have come since it was drawn
      pick(_sel.min(_hits.count - 1))
    } else if (_input.key(k)) {
      _sel = 0
    } else {
      return false
    }
    return true
  }
}

Windows.add("search", SearchWindow.new(), 500)
