// The speed test and the ones before.
import "silden" for Screen, Color, Text
import "Modules/Core/draw" for Draw
import "Modules/Core/store" for Store

class SpeedTab {
  construct new(window) { _w = window }
  name { "SPEED" }
  keys { "Enter start or stop" }
  tick() {}
  draw(r) {
    var s = _w.engine.speed
    var on = s.phase != ""
    var third = (r.w / 3).floor
    var cells = [["DOWNLOAD", s.phase == "download" ? s.now : s.down, Color.ok], ["UPLOAD", s.phase == "upload" ? s.now : s.up, Color.pc]]
    for (i in 0..1) {
      Screen.text(r.x + i * third, r.y, Color.sub, cells[i][0])
      Screen.text(r.x + i * third, r.y + 1, cells[i][1] == null ? Color.line : cells[i][2], Draw.speed(cells[i][1]))
    }
    Screen.text(r.x + 2 * third, r.y, Color.sub, "ANSWER TIME")
    Screen.text(r.x + 2 * third, r.y + 1, Color.text, Draw.ms(s.idle) + Color.ink(Color.sub) + (third < 26 ? "  busy " : "   while busy ") + Color.ink(s.loaded != null && s.idle != null && s.loaded - s.idle > 100 ? Color.bad : Color.text) + Draw.ms(s.loaded))
    var h = (r.h / 3).floor.max(3)
    if (s.graph.count > 0) {
      var top = s.graph.reduce {|a, b| a.max(b) }.max(1)
      Screen.text(r.x, r.y + 3, Color.sub, "top is " + Draw.speed(top))
      Draw.graph(r.x, r.y + 4, r.w.min(s.graph.count), h, s.graph, top, s.phase == "upload" ? Color.pc : Color.ok)
    }
    var y = r.y + 5 + h
    if (s.error != "") y = y - 1 + Draw.flow(r.x, y, r.w, [[Color.bad, s.error]])
    y = y - 1 + Draw.flow(r.x, y + 1, r.w, [[on ? Color.hi : Color.text, on ? "Measuring: %(s.phase) ..." : "Enter measures against %(Store.get("speed")). It takes 20 s and uses what the line can carry in that time."]])
    Draw.head(r.x, y + 3, r.w, Text.left("EARLIER", 22) + Text.right("DOWN", 14) + Text.right("UP", 14) + Text.right("ANSWER", 10) + Text.right("BUSY", 10))
    y = y + 4
    var l = s.results
    var i = l.count - 1
    while (i >= 0 && y < r.bottom) {
      Screen.text(r.x, y, Color.text, Text.left(l[i][0], 22) + Text.right(Draw.speed(l[i][1]), 14) + Text.right(Draw.speed(l[i][2]), 14) + Text.right(Draw.ms(l[i][3]), 10) + Text.right(Draw.ms(l[i][4]), 10))
      i = i - 1
      y = y + 1
    }
  }
  key(k) {
    if (k.name != "enter") return false
    if (_w.engine.speed.phase == "") {
      _w.engine.speed.start()
    } else {
      _w.engine.speed.stop()
    }
    return true
  }
}
