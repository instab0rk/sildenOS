// The map: the internet, the router, and everybody behind it.
import "silden" for Screen, Color, Text
import "Modules/Core/draw" for Draw

class TopologyTab {
  construct new(window) {
    _w = window
    _at = 0
    _across = 1
  }
  name { "TOPOLOGY" }
  keys { "↑↓ Tab choose   Enter details   R look again" }
  tick() {}
  list { _w.engine.discovery.devices.where {|d| !d.router && (d.online || d.label != "") }.toList }

  box_(x, y, w, color, title, a, b, on) {
    Screen.box(x, y, w, 4, on ? Color.hi : color, Color.back, on ? "► " + title : title)
    Screen.text(x + 2, y + 1, color, Text.cut(a, w - 4))
    Screen.text(x + 2, y + 2, Color.sub, Text.cut(b, w - 4))
  }
  draw(r) {
    var e = _w.engine
    var bw = 34
    var mid = r.x + (r.w / 2).floor
    var bx = mid - (bw / 2).floor
    var state = e.monitor.state
    var net = state == "ok" ? Color.inet : (state == "checking" ? Color.sub : Color.bad)
    var out = e.monitor.targets.count > 1 ? e.monitor.targets[1].last : null
    box_(bx, r.y, bw, net, "INTERNET", e.public == null ? "public address not known" : "%(e.public[0])  %(e.public[1])", state == "ok" ? "answers in %(Draw.ms(out))" : "no answer", false)
    Screen.put(mid, r.y + 4, "│", state == "router" || state == "internet" ? Color.bad : Color.line, Color.back)
    var g = e.discovery.router
    box_(bx, r.y + 5, bw, Color.gw, "ROUTER", g == null ? e.info.gateway : "%(g.title)", "%(e.info.gateway)  %(g == null ? "" : g.vendor)", false)
    Screen.put(mid, r.y + 9, "│", Color.line, Color.back)

    var l = list
    var w = 30
    _across = ((r.w + 1) / (w + 1)).floor.max(1)
    var y = r.y + 10
    var rows = ((r.bottom - y - 1) / 4).floor.max(1)
    _at = _at.min(l.count - 1).max(0)
    var first = ((_at / _across).floor - rows + 1).max(0) * _across
    var width = l.count.min(_across) * (w + 1) - 1
    if (l.count == 0) {
      Screen.text(bx, y + 1, Color.sub, e.discovery.state)
      return
    }
    var x0 = r.x + ((r.w - width) / 2).floor.max(0)
    Screen.fill(x0, y, width, 1, "─", Color.line, Color.back)
    Screen.put(mid, y, "┴", Color.line, Color.back)
    for (i in first...l.count.min(first + rows * _across)) {
      var d = l[i]
      var x = x0 + (i % _across) * (w + 1)
      var ry = y + 1 + ((i - first) / _across).floor * 4
      var color = !d.online ? Color.line : (d.own ? Color.pc : (d.named ? Color.ok : Color.unk))
      box_(x, ry, w, color, d.online ? (d.kind == "" ? "device" : d.kind) : "gone", d.title, "%(d.ip)  %(d.online && !d.own ? Draw.ms(d.ms) : "")", i == _at)
    }
    if (first + rows * _across < l.count) Screen.text(r.right - 12, r.bottom - 1, Color.sub, "%(l.count - first - rows * _across) more ↓")
  }
  key(k) {
    var n = list.count
    if (k.name == "tab") {
      _at = n == 0 ? 0 : (_at + (k.shift ? n - 1 : 1)) % n
    } else if (k.name == "down" || k.name == "wheeldown") {
      _at = (_at + _across).min(n - 1).max(0)
    } else if (k.name == "up" || k.name == "wheelup") {
      _at = (_at - _across).max(0)
    } else if (k.name == "enter" && n > 0) {
      _w.page("DEVICES").show(list[_at])
      _w.go("DEVICES")
    } else if (k.char == "r") {
      _w.engine.discovery.now()
    } else {
      return false
    }
    return true
  }
}
