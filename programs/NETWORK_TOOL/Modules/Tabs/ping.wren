// Answer times of the router and the internet, second by second.
import "silden" for Screen, Color, Text
import "Modules/Core/draw" for Draw

class PingTab {
  construct new(window) { _w = window }
  name { "PING" }
  keys { "red ×: no answer" }
  tick() {}
  draw(r) {
    var t = _w.engine.monitor.targets
    if (t.count == 0) return
    var h = (r.h / t.count).floor
    var y = r.y
    for (p in t) {
      var s = p.stats(r.w - 8)
      var top = Draw.nice(s[1] == null ? 10 : s[1])
      Screen.text(r.x, y, Color.hi, Text.left("%(p.name) %(p.ip)", 26) + Color.ink(p.last == null ? Color.bad : Color.ok) + Text.right(Draw.ms(p.last), 9) + Color.ink(Color.sub) + "   average " + Color.ink(Color.text) + Draw.ms(s[0]) + Color.ink(Color.sub) + "   worst " + Color.ink(Color.text) + Draw.ms(s[1]) + Color.ink(Color.sub) + "   jitter " + Color.ink(Color.text) + Draw.ms(s[2]) + Color.ink(Color.sub) + "   lost " + Color.ink(s[3] > 1 ? Color.bad : Color.text) + "%((s[3] * 10).round / 10)\%")
      if (h > 3) {
        Screen.text(r.x, y + 1, Color.sub, Text.right("%(top)", 5))
        Screen.text(r.x, y + h - 2, Color.sub, Text.right("0", 5))
        Draw.graph(r.x + 7, y + 1, r.w - 8, h - 2, p.values, top, p.name == "Router" ? Color.gw : Color.ok)
      }
      y = y + h
    }
  }
  key(k) { false }
}
