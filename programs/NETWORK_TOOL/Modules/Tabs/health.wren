// The last day, minute by minute, and every time it did not work or was slow.
import "silden" for Screen, Color, Text, Rect
import "Modules/Core/text" for Order
import "Modules/Core/draw" for Draw, Scroll
import "Modules/Network/monitor" for Monitor
import "Modules/Network/presence" for Presence

class HealthTab {
  construct new(window) {
    _w = window
    _scroll = Scroll.new()
  }
  name { "HEALTH" }
  keys { "one column a minute   W watch   C check everything now   ↑↓ scroll" }
  tick() {}
  draw(r) {
    var m = _w.engine.monitor
    var l = m.history
    var good = l.count {|x| x[3] == "ok" }
    var lost = 0
    for (o in m.outages) lost = lost + o[1]
    var state = {"ok": "The internet works", "router": "The router does not answer: is this PC still on the Wi-Fi, is the router on?", "internet": "The router answers but the internet does not: the fault is behind the router", "checking": "Checking ..."}[m.state] || m.state
    if (!m.on) state = "Not watched now: W starts it, and so does a scan (R)"
    var y = r.y + Draw.flow(r.x, r.y, r.w, [[!m.on ? Color.hi : (m.state == "ok" ? Color.ok : (m.state == "checking" ? Color.text : Color.bad)), state]])
    if (l.count > 0) y = y + Draw.flow(r.x, y, r.w, [[Color.sub, "Worked in "], [Color.text, "%((good * 1000 / l.count).round / 10)\%"], [Color.sub, " of the last %(l.count) minutes watched"]])
    var h = ((r.h - 12) / 2).floor.max(3).min(10)
    var ms = l.map {|x| x[1] }.toList
    var top = 10
    for (x in ms) if (x != null) top = top.max(x)
    top = Draw.nice(top)
    Screen.text(r.x, y + 1, Color.sub, "answer time, top is %(top) ms")
    if (ms.count > 0) Draw.graph(r.x, y + 2, r.w.min(ms.count), h, ms, top, Color.ok)
    y = y + 3 + h
    Screen.text(r.x, y, Color.sub, "lost, top is 100\%")
    var loss = l.map {|x| x[2] == null ? 0 : x[2] }.toList
    if (loss.count > 0) for (i in (loss.count - r.w).max(0)...loss.count) if (loss[i] > 0) Screen.put(r.x + i - (loss.count - r.w).max(0), y + 1, Draw.levels[(loss[i] * 8 / 100).ceil.max(1).min(8)], Color.bad, Color.back)
    y = y + 3
    Draw.head(r.x, y, r.w, Text.left("WHEN", 22) + Text.left("HOW LONG", 16) + "WHAT")
    y = y + 1
    var all = m.outages.map {|o| [o[0], o[1], Color.bad, o[2] == "router" ? "gone: the router did not answer" : "gone: no internet, the router answered"] }.toList
    all.addAll(m.slow.map {|o| [o[0], o[1], Color.gw, "slow: %(o[2]) ms, usually %(o[3]). " + o[4]] })
    all = Order.by(all.map {|o| [Presence.num_(o[0].replace(" ", "").replace(":", "")), o] }.toList) {|a, b| a[0] > b[0] }.map {|e| e[1] }.toList
    if (all.count == 0) Screen.text(r.x, y, Color.ok, "nothing noted so far")
    var lines = []
    for (o in all) lines.addAll(Draw.row([[Color.text, o[0]], [Color.text, Monitor.time(o[1])], [o[2], o[3]]], [22, 16, (r.w - 39).max(12)]))
    if (y < r.bottom) _scroll.each(Rect.new(r.x, y, r.w - 1, r.bottom - y), lines.count) {|i, ly| Screen.text(r.x, ly, Color.text, lines[i]) }
  }
  key(k) {
    if (k.char == "w") {
      _w.engine.watch()
      return true
    }
    if (k.char != "c") return _scroll.key(k)
    _w.page("TOOLS").start("Health check", "")
    _w.go("TOOLS")
    return true
  }
}
