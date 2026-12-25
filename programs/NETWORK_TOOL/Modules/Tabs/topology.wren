// The map: the internet, the router, and everybody behind it, with what each one is. The chosen one is told about on the right.
import "silden" for Screen, Color, Text
import "Modules/Core/draw" for Draw
import "Modules/Tabs/card" for Card

class TopologyTab {
  construct new(window) {
    _w = window
    _at = 0
    _across = 1
  }
  name { "TOPOLOGY" }
  keys { "↑↓ Tab choose   Enter all about it   G in groups by kind   I look closer   R look again" }
  tick() {}
  // the router is the first, if it has been found
  list {
    var r = _w.engine.discovery.router
    var l = _w.engine.discovery.devices.where {|d| !d.router && (d.online || d.label != "") }.toList
    if (_grouped) {
      var order = ["this PC", "pc", "server", "nas", "phone", "tablet", "watch", "apple", "tv", "speaker", "game", "printer", "camera", "light", "home", "network", "router", "other", ""]
      l.sort {|a, b| rank_(order, a.kind) == rank_(order, b.kind) ? list_(a) < list_(b) : rank_(order, a.kind) < rank_(order, b.kind) }
    }
    if (r != null) l.insert(0, r)
    return l
  }
  rank_(order, k) { order.indexOf(k) < 0 ? 99 : order.indexOf(k) }
  list_(d) { Num.fromString(d.ip.split(".")[-1]) || 0 }

  box_(x, y, w, color, title, lines, on) {
    Screen.box(x, y, w, lines.count + 2, on ? Color.hi : color, Color.back, Text.cut(on ? "► " + title : title, w - 6))
    for (i in 0...lines.count) Screen.text(x + 2, y + 1 + i, i == 0 ? color : (i == 1 ? Color.text : Color.sub), Text.cut(lines[i], w - 4))
  }
  draw(r) {
    var e = _w.engine
    var side = r.w > 118 ? 48 : 0
    var rw = r.w - side
    var bw = 46.min(rw)
    var mid = r.x + (rw / 2).floor
    var bx = mid - (bw / 2).floor
    var state = e.monitor.state
    var net = state == "ok" ? Color.inet : (state == "checking" ? Color.sub : Color.bad)
    var out = e.monitor.targets.count > 1 ? e.monitor.targets[1].last : null
    box_(bx, r.y, bw, net, "INTERNET", [e.public == null ? "public address not known" : "%(e.public[0])  %(e.public[1])", state == "ok" ? "answers in %(Draw.ms(out))" : "no answer"], false)
    Screen.put(mid, r.y + 4, "│", state == "router" || state == "internet" ? Color.bad : Color.line, Color.back)
    var l = list
    var g = e.discovery.router
    var first = g == null ? 0 : 1                    // the first that is not the router
    _at = _at.min(l.count - 1).max(0)
    if (!_moved && l.count > 1) _at = 1
    box_(bx, r.y + 5, bw, Color.gw, "router", g == null ? [e.info.gateway, "", ""] : [g.title, g.what[1], "%(g.ip)  %(Draw.ms(g.ms))"], g != null && _at == 0)
    Screen.put(mid, r.y + 10, "│", Color.line, Color.back)

    var n = l.count - first
    var w = ((rw + 1) / ((rw + 1) / 34).floor.max(1)).floor - 1
    _across = ((rw + 1) / (w + 1)).floor.max(1)
    var y = r.y + 11
    var rows = ((r.bottom - y - 1) / 5).floor.max(1)
    var at = _at - first
    var from = ((at.max(0) / _across).floor - rows + 1).max(0) * _across
    if (n == 0) {
      Screen.text(bx, y + 1, Color.sub, e.discovery.state)
      return
    }
    var width = n.min(_across) * (w + 1) - 1
    var x0 = r.x + ((rw - width) / 2).floor.max(0)
    Screen.fill(x0, y, width, 1, "─", Color.line, Color.back)
    Screen.put(mid, y, "┴", Color.line, Color.back)
    for (i in from...n.min(from + rows * _across)) {
      var d = l[i + first]
      var x = x0 + (i % _across) * (w + 1)
      var ry = y + 1 + ((i - from) / _across).floor * 5
      var color = !d.online ? Color.sub : (d.own ? Color.pc : (d.named ? Color.ok : Color.text))
      var what = d.what[1] == "not known" ? (d.vendor == "" ? "not known what it is" : "from %(d.vendor)") : d.brief(w - 4)
      box_(x, ry, w, color, d.online ? (d.kind == "" ? "device" : d.kind) : "gone", [d.title, what, "%(d.ip)  %(d.online && !d.own ? Draw.ms(d.ms) : "")%(d.room == "" ? "" : "  " + d.room)"], i == at)
    }
    if (from + rows * _across < n) Screen.text(r.x + rw - 12, r.bottom - 1, Color.sub, "%(n - from - rows * _across) more ↓")
    if (side > 0) Card.draw(l[_at], e, r.x + rw + 2, r.y, side - 2, r.h)
  }
  key(k) {
    var l = list
    var n = l.count
    var first = _w.engine.discovery.router == null ? 0 : 1
    var was = _at
    if (k.name == "tab") {
      _at = n == 0 ? 0 : (_at + (k.shift ? n - 1 : 1)) % n
    } else if (k.name == "down" || k.name == "wheeldown") {
      _at = (_at < first ? first : _at + _across).min(n - 1).max(0)
    } else if (k.name == "up" || k.name == "wheelup") {
      _at = _at - _across < first ? 0 : _at - _across
    } else if (k.name == "enter" && n > 0) {
      _w.page("DEVICES").show(l[_at])
      _w.go("DEVICES")
    } else if (k.char == "g") {
      _grouped = !_grouped
    } else if (k.char == "i" && n > 0) {
      if (l[_at].online && !l[_at].own) _w.engine.inquirer.ask(l[_at])
    } else if (k.char == "r") {
      _w.engine.discovery.now()
    } else {
      return false
    }
    if (_at != was) _moved = true
    return true
  }
}
