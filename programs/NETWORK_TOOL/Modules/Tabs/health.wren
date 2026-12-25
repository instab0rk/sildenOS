// The last day, minute by minute, and every time it did not work or was slow.
import "silden" for Screen, Color, Text
import "Modules/Core/draw" for Draw
import "Modules/Network/monitor" for Monitor
import "Modules/Network/presence" for Presence

class HealthTab {
  construct new(window) { _w = window }
  name { "HEALTH" }
  keys { "one column a minute   C check everything now" }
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
    var all = m.outages.map {|o| [o[0], o[1], Color.bad, o[2] == "router" ? "gone: the router did not answer" : "gone: no internet, the router answered"] }.toList
    all.addAll(m.slow.map {|o| [o[0], o[1], Color.gw, "slow: %(o[2]) ms, usually %(o[3]). " + o[4]] })
    all.sort {|a, b| Presence.num_(a[0].replace(" ", "").replace(":", "")) > Presence.num_(b[0].replace(" ", "").replace(":", "")) }
    if (all.count == 0) Screen.text(r.x, y, Color.ok, "nothing noted so far")
    for (o in all) {
      if (y >= r.bottom) break
      Screen.text(r.x, y, Color.text, Text.left(o[0], 22) + Text.left(Monitor.time(o[1]), 16) + Color.ink(o[2]) + Text.cut(o[3], r.w - 38))
      y = y + 1
    }
  }
  key(k) {
    if (k.char != "c") return false
    _w.page("TOOLS").start("Health check", "")
    _w.go("TOOLS")
    return true
  }
}
