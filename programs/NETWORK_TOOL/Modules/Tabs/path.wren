// The way to a server, router by router, again and again.
import "silden" for Screen, Color, Rect
import "Modules/Core/draw" for Draw, Scroll
import "Modules/Core/text" for Words
import "Modules/Core/bytes" for Ip
import "Modules/Core/store" for Store

class PathTab {
  construct new(window) {
    _w = window
    _scroll = Scroll.new()
  }
  name { "PATH" }
  keys { "Space start and stop   Enter another address" }
  tick() {}
  draw(r) {
    var p = _w.engine.path
    if (p.target == null) {
      Draw.flow(r.x, r.y, r.w, [[Color.text, "Space follows the way to %(Store.get("trace")), router by router. "], [Color.sub, "Enter asks for another address first."]])
      return
    }
    var y = r.y + Draw.flow(r.x, r.y, r.w, [[Color.hi, "The way to %(p.target)   "], [Color.sub, p.on ? "going on, round %(p.rounds)" : "stopped"]]) + 1
    if (p.error != "") {
      Draw.flow(r.x, y, r.w, [[Color.bad, p.error]])
      return
    }
    // the name goes on below when it is long; the little graph is there when there is room
    var graph = r.w >= 120 ? 28 : 0
    var wide = (r.w - 60 - graph - (graph > 0 ? 2 : 0)).max(12)
    var small = r.w < 72
    var widths = small ? [-2, 2, 16, wide.min(r.w - 38), -9, -7] : [-2, 2, 16, wide, -9, -10, -10, -9]
    Screen.text(r.x, y, Color.sub, Draw.row((small ? ["#", "", "ADDRESS", "NAME", "AVERAGE", "LOST"] : ["#", "", "ADDRESS", "NAME", "AVERAGE", "BEST", "WORST", "LOST"]).map {|t| [Color.sub, t] }.toList, widths)[0])
    y = y + 1
    var rows = []
    var hops = []
    var before = 0
    for (h in p.hops) {
      var avg = h.average
      var c = h.ip == null ? Color.line : (Ip.private(h.ip) ? Color.gw : Color.text)
      var jump = avg != null && avg - before > 60
      var lost = [c, h.ip == null ? "" : "%(h.loss.round)\%"]
      var cells = [[c, "%(h.n)"], [c, ""], [c, h.ip == null ? "does not say" : h.ip], [c, h.name], [jump ? Color.gw : c, Draw.ms(avg)]]
      if (small) {
        cells.add(lost)
      } else {
        cells.addAll([[c, Draw.ms(h.best)], [c, Draw.ms(h.worst)], lost])
      }
      var lines = Draw.row(cells, widths)
      rows.add(lines)
      hops.add(h)
      if (avg != null) before = avg
    }
    var count = rows.count
    for (l in Words.wrap("Orange: in your own network. A router in the middle that is slow or loses packets is fine as long as those after it are not: many answer such questions last.", r.w - 1)) rows.add([Color.ink(Color.sub) + l])
    rows.insert(count, [""])
    var lines = []
    for (i in 0...rows.count) for (j in 0...rows[i].count) lines.add([rows[i][j], j == 0 && i < count ? hops[i] : null])
    _scroll.each(Rect.new(r.x, y, r.w - 1, r.bottom - y), lines.count) {|i, ly|
      Screen.text(r.x, ly, Color.text, lines[i][0])
      var h = lines[i][1]
      if (graph > 0 && h != null && h.ip != null) Draw.graph(r.x + r.w - 2 - graph, ly, graph, 1, h.times, Draw.nice(h.worst == null ? 10 : h.worst), Color.ok)
    }
  }
  key(k) {
    var p = _w.engine.path
    if (k.name == "enter") {
      _w.ask.start("Address or name", "", _w.names) {|s|
        if (s != "") p.start(s, _w.engine.info.dns)
      }
      return true
    }
    if (k.char == " ") {
      if (p.on) {
        p.stop()
      } else if (_w.engine.online) {
        p.start(p.target == null ? Store.get("trace") : p.target, _w.engine.info.dns)
      }
      return true
    }
    return p.target != null && _scroll.key(k)
  }
}
