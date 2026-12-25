// Everybody on the network, now and earlier, and all that is known about the chosen one.
import "silden" for Screen, Sys, Color, Text, Net
import "Modules/Core/draw" for Draw, Rows
import "Modules/Tools/ports" for Ports

class DevicesTab {
  construct new(window) {
    _w = window
    _rows = Rows.new()
  }
  name { "DEVICES" }
  keys { "↑↓ choose   L name it   N note   P ports   W wake   Del forget   R look again" }
  list { _w.engine.discovery.devices }
  show(d) { _rows.at = list.indexOf(d).max(0) }
  chosen { list.count == 0 ? null : list[_rows.at.min(list.count - 1)] }
  tick() {
    if (_scan != null && _scan.done) {
      if (_scanned != null) _scanned.ports = _scan.open
      _w.engine.discovery.save()
      _scan = null
    }
  }
  draw(r) {
    var side = r.w > 110 ? 46 : 0
    var w = r.w - side
    var l = list
    var online = l.count {|d| d.online }
    var wide = (w - 62).max(10)
    Draw.head(r.x, r.y, w, "  " + Text.left("ADDRESS", 16) + Text.left("NAME", wide) + " " + Text.left("KIND", 9) + Text.left("MADE BY", 22) + Text.right("TIME", 9))
    var h = (side > 0 ? r.h - 3 : r.h - 14).max(4)
    _rows.fit(l.count, h)
    for (i in _rows.top...l.count.min(_rows.top + h)) {
      var d = l[i]
      var y = r.y + 1 + i - _rows.top
      var on = i == _rows.at
      if (on) Screen.fill(r.x, y, w - 1, 1, " ", Color.text, Color.node)
      var c = !d.online ? Color.line : (d.router ? Color.gw : (d.own ? Color.pc : (d.named ? Color.ok : Color.text)))
      Screen.text(r.x, y, c, on ? Color.node : Color.back, (d.online ? "● " : "○ ") + Text.left(d.ip, 16) + Text.left(d.title, wide) + " " + Text.left(d.kind, 9) + Text.left(d.vendor, 22) + Text.right(d.own ? "" : (d.online ? Draw.ms(d.ms) : "gone"), 9))
    }
    Draw.head(r.x, r.y + h + 2, w, "%(online) here now, %(l.count) known on this network")
    var d = chosen
    if (d == null) return
    if (side > 0) {
      details_(d, r.x + w, r.y, side)
    } else {
      details_(d, r.x, r.y + h + 3, r.w)
    }
  }
  details_(d, x, y, w) {
    Screen.text(x, y, Color.hi, Text.cut(d.title, w))
    var rows = [["address", d.ip], ["hardware", d.mac], ["made by", d.vendor == "" ? "not known" : d.vendor], ["its name", d.name == "" ? "does not say" : d.name], ["kind", d.kind], ["offers", d.services.join(", ")], ["first seen", d.first], ["last seen", d.online ? "now" : d.last], ["note", d.note]]
    var i = 1
    for (p in rows) {
      if (p[1] != "") {
        Draw.pair(x, y + 1 + i, w, p[0], p[1])
        i = i + 1
      }
    }
    var ms = d.times.where {|t| t != null }.toList
    if (ms.count > 1) {
      var top = Draw.nice(ms.reduce {|a, b| a.max(b) })
      Screen.text(x, y + 2 + i, Color.sub, "answer time, top is %(top) ms")
      Draw.graph(x, y + 3 + i, w.min(d.times.count).min(w - 2), 3, d.times, top, Color.ok)
      i = i + 5
    }
    if (_scan != null && _scanned == d) {
      Screen.text(x, y + 2 + i, Color.sub, "looking for open ports ")
      Draw.meter(x + 24, y + 2 + i, 18, _scan.progress, Color.ok)
    } else if (d.ports.count > 0) {
      Screen.text(x, y + 2 + i, Color.sub, "open ports")
      for (p in d.ports) {
        i = i + 1
        if (y + 2 + i >= Screen.rows - 4) break
        Screen.text(x, y + 2 + i, Ports.risky[p] == null ? Color.text : Color.gw, Text.cut("%(Text.right(p, 6))  %(Ports.name(p))", w))
      }
    }
  }
  key(k) {
    if (_rows.key(k)) return true
    var d = chosen
    if (k.name == "click") {
      var i = _rows.top + Sys.mouseY - Screen.view.y - 4
      if (i >= 0 && i < list.count) _rows.at = i
      return true
    }
    if (k.char == "r") {
      _w.engine.discovery.now()
      return true
    }
    if (d == null) return false
    if (k.char == "l") {
      _w.ask.start("What is it called", d.label) {|s|
        d.label = s
        _w.engine.discovery.save()
      }
    } else if (k.char == "n") {
      _w.ask.start("Note", d.note) {|s|
        d.note = s
        _w.engine.discovery.save()
      }
    } else if (k.char == "p" || k.name == "enter") {
      if (_scan != null) _scan.stop()
      _scanned = d
      _scan = Ports.common(d.ip)
    } else if (k.char == "w") {
      for (i in 0...3) Net.wake(d.mac)
      Sys.status(Color.ok, "Sent a wake-up call to %(d.title)")
    } else if (k.name == "delete") {
      _w.engine.discovery.forget(d)
    } else {
      return false
    }
    return true
  }
}
