// The search window (Start+Space). It finds programs, the places of sildenOS (files, editor, Firefox ...), and files and folders in /home and /src by
// their names; also every setting, commands, sums such as 12*3.5, and the web. The kernel goes through the folders in the background and finds the files (src/kernel/windows.c); the rest is here.
import "silden" for Screen, Sys, Color, Text, File, Programs, Search, Setting, Windows, Window, Input, Later, Commands
import "/src/config/settings" for Settings

// 2 + 3 * (4 - 1) ^ 2, 20% of a number as 0.2 * n. The answer, or null when it is not a sum
class Sum {
  static of(text) {
    var digit = false
    var sign = false
    for (c in text) {
      if ("0123456789".contains(c)) {
        digit = true
      } else if ("+-*/^\%".contains(c)) {
        sign = true
      } else if (!" .,()".contains(c)) {
        return null
      }
    }
    return digit && sign ? Sum.new(text).answer : null
  }
  construct new(text) {
    _s = text.replace(" ", "").replace(",", ".") + "="
    _i = 0
    _bad = false
  }
  now { _s[_i] }
  answer {
    var v = sum
    return _bad || now != "=" || v.isNan || v.isInfinity ? null : v
  }
  sum {
    var v = product
    while (now == "+" || now == "-") {
      var plus = now == "+"
      _i = _i + 1
      v = plus ? v + product : v - product
    }
    return v
  }
  product {
    var v = power
    while (now == "*" || now == "/" || now == "\%") {
      var how = now
      _i = _i + 1
      var w = power
      v = how == "*" ? v * w : (how == "/" ? v / w : v % w)
    }
    return v
  }
  power {
    if (now == "-") {
      _i = _i + 1
      return -power
    }
    var v = one
    if (now != "^") return v
    _i = _i + 1
    return v.pow(power)
  }
  one {
    if (now == "(") {
      _i = _i + 1
      var v = sum
      if (now == ")") _i = _i + 1 else _bad = true
      return v
    }
    var from = _i
    while ("0123456789.".contains(now)) _i = _i + 1
    var v = Num.fromString(_s[from..._i])
    if (v == null) _bad = true
    return v == null ? 0 : v
  }
}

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
      ["QUICK SETTINGS", "Start+A", Fn.new { Windows.open("quick") }], ["ALL THE KEYS", "Start+H", Fn.new { Windows.open("shortcuts") }], ["CALENDAR", "Start+C", Fn.new { Windows.open("calendar") }],
      ["SCREENS AND MONITOR", "Start+Shift+M", Fn.new { Windows.open("screens") }], ["BLUETOOTH", "Start+K", Fn.new { Windows.open("bluetooth") }],
      ["CLAUDE CODE", "claude window", Fn.new { Windows.open("claude") }],
      ["LIGHTS", "lights window", Fn.new { Windows.open("lights") }], ["RGB LIGHTS", "lights window", Fn.new { Windows.open("lights") }],
      ["DEVICES", "devices", Fn.new { Windows.open("devices") }], ["DEVICE MANAGER", "devices", Fn.new { Windows.open("devices") }], ["SOUND OUTPUT", "devices", Fn.new { Windows.open("devices") }]]
  }
  open(text) {
    _input.text = text
    _sel = 0
    _programs = Programs.names
    _running = Programs.running
    _apps = Programs.apps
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
    // Firefox, Steam, Discord, games: before everything else that fits as well
    for (a in _apps) {
      if (a[0] == "firefox" && !Sys.firefoxTab) continue
      var r = Search.fits(q, a[1])
      if (r >= 0 && (typed || a[2] == "program")) hits.add(Hit.new("program", r * 10 - (a[2] == "program" ? 2 : 1), a[1], a[3] ? "program, running" : (a[2].startsWith("game") ? "game in Steam" : "program"), Fn.new { Later.run("programs start \"%(a[0])\"") }))
    }
    var f = 0
    for (tab in Sys.tabs) {
      f = f + 1
      var n = tab == "WEB" ? (Sys.firefoxTab ? "FIREFOX" : "SILDENWEB") : (tab == "TERMINAL" ? "TERMINALS" : tab)
      if (_programs.any {|p| Text.lower(p) == Text.lower(tab) } || _apps.any {|a| Text.lower(a[1]) == Text.lower(n) }) continue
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
      for (i in Settings.all) {                       // they open their place in SETTINGS
        var where = Settings.groups[i.group]
        var r = Search.fits(q, i.name)
        if (r < 0) r = Search.fits(q, "%(i.name) %(where)")
        if (r >= 0 && r < 3) hits.add(Hit.new("setting", r * 10 + 4, i.name, "setting, " + Text.lower(where), Fn.new { Later.run("settings %(Settings.words[i.group]) %(i.id)") }))
      }
      var sum = Sum.of(q)
      if (sum != null) hits.add(Hit.new("answer", -1, "= %(sum)", "Enter copies it", Fn.new {
        Sys.copy("%(sum)")
        Sys.status(Color.text, "Copied: %(sum)")
      }))
      if (q.trim().count > 1 && Commands.has(q.trim().split(" ")[0])) hits.add(Hit.new("command", q.trim().contains(" ") ? 5 : 25, q.trim(), "command", Fn.new { Later.show(q.trim()) }))
      if (sum == null && q.trim().count > 1) hits.add(Hit.new("web", 900, q.trim(), "search the web", Fn.new { Later.run("web \"%(q.trim().replace("\"", ""))\"") }))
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
    var most = (Screen.rows - 9).min(16)
    if (_hits.count > most) _hits = _hits.take(most - 1).toList + (_hits[-1].kind == "web" ? [_hits[-1]] : [])
    _sel = _sel.min(_hits.count - 1).max(0)
    var r = frame((Screen.cols - w) / 2, Screen.rows > 36 ? Screen.rows / 5 : 2, w, _hits.count.max(1) + 6, "SEARCH")
    var x = r.x + 2
    var y = r.y + 1
    var wide = w - 4
    Screen.text(x, y, Color.hi, node, ">")
    _input.draw(x + 2, y, wide - 4, Color.hi, node)
    if (_input.text == "") Screen.text(x + 3, y, Color.sub, node, "programs, files, settings, commands, a sum, or the web")
    Screen.fill(r.x + 1, y + 1, w - 2, 1, "─", Color.line, node)
    for (i in 0..._hits.count) {
      var h = _hits[i]
      var on = i == _sel
      var bg = on ? Color.input : node
      var file = h.kind == "file" || h.kind == "folder"
      var name = file ? h.note[0] : h.name
      var note = file ? h.note[1] : h.note
      var half = (wide / 2).floor
      if (note.count > half) note = "..." + Text.tail(note, half - 3)
      Screen.fill(r.x + 1, y + 2 + i, w - 2, 1, " ", Color.text, bg)
      Screen.text(x, y + 2 + i, on ? Color.hi : (h.kind == "folder" ? Color.pc : (file || h.kind == "web" ? Color.text : Color.gw)), bg, (on ? "> " : "  ") + Text.cut(name, wide - note.count - 4))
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
      if (Sys.mouseY == rect.y + 1) _input.mouse(true) else pick(Sys.mouseY - rect.y - 3)
    } else if (k.name == "drag" || k.name == "drop") {
      if (Sys.dragY != rect.y + 1) return false
      if (k.name == "drag") _input.mouse(false)
    } else if (k.name == "up" || k.name == "wheelup") {
      _sel = (_sel - 1).max(0)
    } else if (k.name == "down" || k.name == "wheeldown" || k.name == "tab") {
      _sel = (_sel + 1).min(_hits.count - 1).max(0)
    } else if (k.name == "enter") {
      _hits = find()                                  // keys may have come since it was drawn
      pick(_sel.min(_hits.count - 1))
    } else {
      var was = _input.text
      if (!_input.key(k)) return false
      if (_input.text != was) _sel = 0                // what is found is another list
    }
    return true
  }
}

Windows.add("search", SearchWindow.new(), 500)
