// The map: the internet, the router, and everybody behind it, with what each one is. It scrolls like a web page; the arrow keys go
// from one to the next in every direction. The chosen one is told about in the panel at the right.
import "silden" for Screen, Color, Text, Rect, Sys
import "Modules/Core/draw" for Draw, Scroll
import "Modules/Core/text" for Order, Words

class TopologyTab {
  construct new(window) {
    _w = window
    _scroll = Scroll.new()
    _boxes = []
  }
  name { "TOPOLOGY" }
  keys { "←↑↓→ choose   Enter all about it   wheel, PgUp PgDn scroll   G in groups by kind   I look closer" }
  tick() {}
  // the router is the first, if it has been found. Before the first scan: those that were here earlier
  list {
    var e = _w.engine.discovery
    var r = e.router
    var l = e.devices.where {|d| !d.router && (d.online || d.label != "" || e.rounds == 0) }.toList
    if (_grouped == true) {
      var order = ["this PC", "pc", "server", "nas", "phone", "tablet", "watch", "apple", "tv", "speaker", "game", "printer", "camera", "light", "home", "network", "router", "other", ""]
      l = Order.by(l.map {|d| [rank_(order, d.kind) * 1000 + list_(d), d] }.toList) {|a, b| a[0] < b[0] }.map {|e| e[1] }.toList
    }
    if (r != null) l.insert(0, r)
    return l
  }
  rank_(order, k) { order.indexOf(k) < 0 ? 99 : order.indexOf(k) }
  list_(d) { Num.fromString(d.ip.split(".")[-1]) || 0 }

  // what is in a box, wrapped: [[line, colour] ...]
  text_(lines, color, w) {
    var o = []
    for (i in 0...lines.count) if (lines[i] != "") for (s in Words.wrap(lines[i], w - 4)) o.add([s, i == 0 ? color : (i == 1 ? Color.text : Color.sub)])
    return o
  }
  // line by line, because the first and the last one may be half out of sight
  box_(x, at, w, h, color, title, text, on) {
    var c = on ? Color.hi : color
    if (_scroll.shows(at)) {
      title = Text.cut(on ? "► " + title : title, w - 6)
      Screen.text(x, _scroll.y(at), c, "┌─ " + Color.ink(on ? Color.hi : color) + title + Color.ink(c) + " " + "─" * (w - title.count - 5) + "┐")
    }
    for (i in 0...h - 2) if (_scroll.shows(at + 1 + i)) {
      var y = _scroll.y(at + 1 + i)
      Screen.put(x, y, "│", c, Color.back)
      Screen.put(x + w - 1, y, "│", c, Color.back)
      if (i < text.count) Screen.text(x + 2, y, text[i][1], text[i][0])
    }
    if (_scroll.shows(at + h - 1)) Screen.text(x, _scroll.y(at + h - 1), c, "└" + "─" * (w - 2) + "┘")
  }
  put_(x, at, s, color) {
    if (_scroll.shows(at)) Screen.text(x, _scroll.y(at), color, s)
  }

  draw(r) {
    var e = _w.engine
    var l = list
    var g = e.discovery.router
    var first = g == null ? 0 : 1                    // the first that is not the router
    var chosen = _w.device
    _at = chosen == null ? -1 : l.indexOf(chosen)
    if (_at < 0 && l.count > 0) {
      _at = first.min(l.count - 1)
      _w.device = l[_at]
    }
    var rw = r.w - 1                                 // the last column says how far down this is
    var bw = 46.min(rw)
    var mid = r.x + (rw / 2).floor
    var bx = mid - (bw / 2).floor
    // where everything goes
    var state = e.awake ? e.monitor.state : "off"
    var net = state == "ok" ? Color.inet : (state == "checking" || state == "off" ? Color.sub : Color.bad)
    var out = e.monitor.targets.count > 1 ? e.monitor.targets[1].last : null
    var top = text_([e.public == null ? "public address not known" : "%(e.public[0])  %(e.public[1])", state == "ok" ? "answers in %(Draw.ms(out))" : (state == "off" ? "not asked yet" : "no answer")], net, bw)
    var own = text_(g == null ? [e.info.gateway] : [g.title, g.what[1], "%(g.ip)  %(g.ms == null ? "" : Draw.ms(g.ms))"], Color.gw, bw)
    var rat = top.count + 3
    var line = rat + own.count + 3                   // the line that the devices hang from
    var w = ((rw + 1) / ((rw + 1) / 34).floor.max(1)).floor - 1
    var across = ((rw + 1) / (w + 1)).floor.max(1)
    var n = l.count - first
    var width = n.min(across) * (w + 1) - 1
    var x0 = r.x + ((rw - width) / 2).floor.max(0)
    _boxes = []                                      // [x, line, width, height, text] of every one in the list
    if (first == 1) _boxes.add([bx, rat, bw, own.count + 2, own])
    var y = line + 1
    var i = 0
    while (i < n) {
      var row = l[i + first...(i + first + across).min(l.count)].map {|d| text_(told_(d), color_(d), w) }.toList
      var h = row.reduce(3) {|a, t| a.max(t.count) } + 2
      for (j in 0...row.count) _boxes.add([x0 + j * (w + 1), y, w, h, row[j]])
      i = i + across
      y = y + h
    }
    var asked = []
    if (e.discovery.rounds == 0) {
      asked = Words.wrap(e.scanning ? "Scanning: every address of this network is asked ..." : (n > 0 ? "These were here before. R looks who is here now." : "Nothing has been scanned yet. Press R, or click on \" R scan \", to see who is on this network."), rw)
    }
    _scroll.begin(Rect.new(r.x, r.y, rw, r.h), y + (asked.count == 0 ? 0 : asked.count + 1))
    box_(bx, 0, bw, top.count + 2, net, "INTERNET", top, false)
    put_(mid, rat - 1, "│", state == "router" || state == "internet" ? Color.bad : Color.line)
    box_(bx, rat, bw, own.count + 2, Color.gw, "router", own, g != null && _at == 0)
    if (n > 0) {
      put_(mid, line - 1, "│", Color.line)
      put_(x0, line, "─" * width, Color.line)
      put_(mid, line, "┴", Color.line)
    }
    for (i in first...l.count) {
      var d = l[i]
      var b = _boxes[i]
      if (b[1] + b[3] >= _scroll.top && b[1] <= _scroll.top + r.h) box_(b[0], b[1], b[2], b[3], color_(d), d.online ? (d.kind == "" ? "device" : d.kind) : (e.discovery.rounds == 0 ? "seen before" : "gone"), b[4], i == _at)
    }
    for (i in 0...asked.count) put_(r.x + ((rw - asked[i].count) / 2).floor, y + 1 + i, asked[i], Color.hi)
    _scroll.end()
    _scroll.more_(Rect.new(r.x, r.y, rw, r.h))
  }
  color_(d) { !d.online ? Color.sub : (d.own ? Color.pc : (d.named ? Color.ok : Color.text)) }
  told_(d) {
    var what = d.what[1] == "not known" ? (d.vendor == "" ? "not known what it is" : "from %(d.vendor)") : d.what[1]
    return [d.title, what == d.title ? "" : what, "%(d.ip)  %(d.online && !d.own && d.ms != null ? Draw.ms(d.ms) : "")".trimEnd() + (d.room == "" ? "" : "  " + d.room)]
  }

  // the next one in a direction: the nearest row that way, and in it the box that is closest to where we came from
  move_(way) {
    if (_boxes.count == 0) return
    var b = _boxes[_at]
    var to = _at
    if (way == "left" || way == "right") {
      to = (_at + (way == "left" ? -1 : 1)).max(0).min(_boxes.count - 1)
      _middle = null
    } else {
      if (_middle == null) _middle = b[0] + b[2] / 2
      var best = null
      for (i in 0..._boxes.count) {
        var c = _boxes[i]
        var far = way == "up" ? b[1] - c[1] : c[1] - b[1]
        if (far > 0) {
          var score = far * 1000 + (c[0] + c[2] / 2 - _middle).abs
          if (best == null || score < best) {
            best = score
            to = i
          }
        }
      }
      if (to == _at) _scroll.to(way == "up" ? 0 : 100000)
    }
    choose_(to)
    b = _boxes[to]
    // the top of the map comes along with the router; below it, the next row can be seen a little
    _scroll.show(b[1] < 12 ? 0 : b[1] - 1, b[1] + b[3])
  }
  choose_(i) {
    var l = list
    if (i >= l.count) return
    _at = i
    _w.device = l[i]
  }
  key(k) {
    if (["left", "right", "up", "down"].contains(k.name)) {
      move_(k.name)
    } else if (k.name == "click" || k.name == "doubleclick") {
      var line = _scroll.hit
      if (line == null) return false
      for (i in 0..._boxes.count) {
        var b = _boxes[i]
        if (line >= b[1] && line < b[1] + b[3] && Sys.mouseX >= b[0] && Sys.mouseX < b[0] + b[2]) {
          choose_(i)
          _middle = null
          if (k.name == "doubleclick") open_()
        }
      }
    } else if (k.name == "enter") {
      open_()
    } else if (k.char == "g") {
      _grouped = !(_grouped == true)
    } else if (k.char == "i") {
      var d = _w.device
      if (d != null && d.online && !d.own) _w.engine.inquirer.ask(d)
    } else {
      return _scroll.key(k)
    }
    return true
  }
  open_() {
    if (_w.device == null) return
    _w.page("DEVICES").show(_w.device)
    _w.go("DEVICES")
  }
}
