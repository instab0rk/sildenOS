// The way to a server, router by router, again and again.
import "silden" for Screen, Color, Text
import "Modules/Core/draw" for Draw
import "Modules/Core/bytes" for Ip
import "Modules/Core/store" for Store

class PathTab {
  construct new(window) { _w = window }
  name { "PATH" }
  keys { "Enter another address   Space stop and go on" }
  tick() {}
  draw(r) {
    var p = _w.engine.path
    if (p.target == null) p.start(Store.get("trace"), _w.engine.info.dns)
    Screen.text(r.x, r.y, Color.hi, "The way to %(p.target)" + Color.ink(Color.sub) + (p.on ? "   going on, round %(p.rounds)" : "   stopped"))
    if (p.error != "") Screen.text(r.x, r.y + 2, Color.bad, p.error)
    var wide = (r.w - 92).max(16)
    Draw.head(r.x, r.y + 2, r.w, " #  " + Text.left("ADDRESS", 17) + Text.left("NAME", wide) + Text.right("AVERAGE", 10) + Text.right("BEST", 10) + Text.right("WORST", 10) + Text.right("LOST", 7))
    var y = r.y + 3
    var before = 0
    for (h in p.hops) {
      if (y >= r.bottom) break
      var avg = h.average
      var c = h.ip == null ? Color.line : (Ip.private(h.ip) ? Color.gw : Color.text)
      var jump = avg != null && avg - before > 60
      Screen.text(r.x, y, c, Text.right(h.n, 2) + "  " + Text.left(h.ip == null ? "does not say" : h.ip, 17) + Text.left(h.name, wide) + Color.ink(jump ? Color.gw : c) + Text.right(Draw.ms(avg), 10) + Color.ink(c) + Text.right(Draw.ms(h.best), 10) + Text.right(Draw.ms(h.worst), 10) + Text.right(h.ip == null ? "" : "%(h.loss.round)\%", 7))
      var top = Draw.nice(h.worst == null ? 10 : h.worst)
      if (h.ip != null) Draw.graph(r.x + wide + 62, y, (r.w - wide - 62).min(28), 1, h.times, top, Color.ok)
      if (avg != null) before = avg
      y = y + 1
    }
    if (y < r.bottom - 2) {
      Screen.text(r.x, y + 1, Color.sub, "Orange: in your own network. A router in the middle that is slow or loses packets")
      Screen.text(r.x, y + 2, Color.sub, "is fine as long as those after it are not: many answer such questions last.")
    }
  }
  key(k) {
    var p = _w.engine.path
    if (k.name == "enter") {
      _w.ask.start("Address or name", "") {|s|
        if (s != "") p.start(s, _w.engine.info.dns)
      }
      return true
    }
    if (k.char == " ") {
      if (p.on) {
        p.stop()
      } else if (p.target != null) {
        p.start(p.target, _w.engine.info.dns)
      }
      return true
    }
    return false
  }
}
