// The last day, minute by minute, and every time it did not work.
import "silden" for Screen, Color, Text
import "Modules/Core/draw" for Draw
import "Modules/Network/monitor" for Monitor

class HealthTab {
  construct new(window) { _w = window }
  name { "HEALTH" }
  keys { "one column a minute" }
  tick() {}
  draw(r) {
    var m = _w.engine.monitor
    var l = m.history
    var good = l.count {|x| x[3] == "ok" }
    var lost = 0
    for (o in m.outages) lost = lost + o[1]
    var state = {"ok": "The internet works", "router": "The router does not answer: is this PC still on the Wi-Fi, is the router on?", "internet": "The router answers but the internet does not: the fault is behind the router", "checking": "Checking ..."}[m.state] || m.state
    Screen.text(r.x, r.y, m.state == "ok" ? Color.ok : (m.state == "checking" ? Color.text : Color.bad), state)
    if (l.count > 0) Screen.text(r.x, r.y + 1, Color.sub, "Worked in " + Color.ink(Color.text) + "%((good * 1000 / l.count).round / 10)\%" + Color.ink(Color.sub) + " of the last %(l.count) minutes watched")
    var h = ((r.h - 12) / 2).floor.max(3).min(10)
    var ms = l.map {|x| x[1] }.toList
    var top = 10
    for (x in ms) if (x != null) top = top.max(x)
    top = Draw.nice(top)
    Screen.text(r.x, r.y + 3, Color.sub, "answer time, top is %(top) ms")
    if (ms.count > 0) Draw.graph(r.x, r.y + 4, r.w.min(ms.count), h, ms, top, Color.ok)
    var y = r.y + 5 + h
    Screen.text(r.x, y, Color.sub, "lost, top is 100\%")
    var loss = l.map {|x| x[2] == null ? 0 : x[2] }.toList
    if (loss.count > 0) for (i in (loss.count - r.w).max(0)...loss.count) if (loss[i] > 0) Screen.put(r.x + i - (loss.count - r.w).max(0), y + 1, Draw.levels[(loss[i] * 8 / 100).ceil.max(1).min(8)], Color.bad, Color.back)
    y = y + 3
    Draw.head(r.x, y, r.w, Text.left("WHEN", 22) + Text.left("HOW LONG", 16) + "WHAT")
    y = y + 1
    if (m.outages.count == 0) Screen.text(r.x, y, Color.ok, "nothing noted so far")
    var i = m.outages.count - 1
    while (i >= 0 && y < r.bottom) {
      var o = m.outages[i]
      Screen.text(r.x, y, Color.text, Text.left(o[0], 22) + Text.left(Monitor.time(o[1]), 16) + (o[2] == "router" ? "the router did not answer" : "no internet, the router answered"))
      i = i - 1
      y = y + 1
    }
  }
  key(k) { false }
}
