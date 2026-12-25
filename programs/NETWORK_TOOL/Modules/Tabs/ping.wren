// Answer times of the router and the internet, second by second.
import "silden" for Screen, Color, Text
import "Modules/Core/draw" for Draw

class PingTab {
  construct new(window) { _w = window }
  name { "PING" }
  keys { "Enter start   red ×: no answer" }
  tick() {}
  draw(r) {
    var t = _w.engine.monitor.targets
    if (t.count == 0) {
      Draw.flow(r.x, r.y, r.w, [[Color.text, "Enter pings the router and the internet every second, and goes on with it. "], [Color.sub, "A scan (R) starts this too."]])
      return
    }
    var h = (r.h / t.count).floor
    var y = r.y
    for (p in t) {
      var s = p.stats(r.w - 8)
      var top = Draw.nice(s[1] == null ? 10 : s[1])
      var n = Draw.flow(r.x, y, r.w, [[Color.hi, Text.left("%(p.name) %(p.ip)", 26)], [p.last == null ? Color.bad : Color.ok, Text.right(Draw.ms(p.last), 9) + "   "], [Color.text, "average %(Draw.ms(s[0]))   "], [Color.text, "worst %(Draw.ms(s[1]))   "], [Color.text, "jitter %(Draw.ms(s[2]))   "], [s[3] > 1 ? Color.bad : Color.text, "lost %((s[3] * 10).round / 10)\%"]])
      if (h > n + 2) {
        Screen.text(r.x, y + n, Color.sub, Text.right("%(top)", 5))
        Screen.text(r.x, y + h - 2, Color.sub, Text.right("0", 5))
        Draw.graph(r.x + 7, y + n, r.w - 8, h - 1 - n, p.values, top, p.name == "Router" ? Color.gw : Color.ok)
      }
      y = y + h
    }
  }
  key(k) {
    if (k.name != "enter") return false
    _w.engine.watch()
    return true
  }
}
