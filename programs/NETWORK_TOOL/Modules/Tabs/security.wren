// What the security checks found.
import "silden" for Screen, Color, Text, Sys
import "Modules/Core/draw" for Draw, Rows

class SecurityTab {
  construct new(window) {
    _w = window
    _rows = Rows.new()
  }
  name { "SECURITY" }
  keys { "Enter check now   ↑↓ scroll   A all devices here are mine   Y the router is new, that is right" }
  tick() {}
  draw(r) {
    var c = _w.engine.checks
    if (c.running) {
      Screen.text(r.x, r.y, Color.hi, "Checking the router, %(_w.engine.discovery.online - 1) devices and the way out ...")
      Draw.meter(r.x, r.y + 2, 40, c.progress, Color.ok)
      return
    }
    if (c.when == "") {
      Screen.text(r.x, r.y, Color.text, "Enter looks at the router, the open ports of every device, the name server, the Wi-Fi and the way out.")
      Screen.text(r.x, r.y + 1, Color.sub, "It greets 60 ports on each device and logs in nowhere. Only do this on your own network.")
      return
    }
    var g = c.grade
    Screen.text(r.x, r.y, Color.sub, "GRADE " + Color.ink(g == "A" || g == "B" ? Color.ok : (g == "C" ? Color.gw : Color.bad)) + g + Color.ink(Color.sub) + "   %(c.score) of 100, %(c.when)" + (c.gone.count == 0 ? "" : Color.ink(Color.ok) + Text.cut("   put right since the last time: " + c.gone.join("; "), (r.w - 45).max(0))))
    var l = c.list
    var h = ((r.h - 2) / 2).floor
    _rows.fit(l.count, h)
    for (i in _rows.top...l.count.min(_rows.top + h)) {
      var f = l[i]
      var y = r.y + 2 + (i - _rows.top) * 2
      var color = [Color.ok, Color.pc, Color.gw, Color.bad][f.level]
      Screen.text(r.x, y, color, Text.cut(["● ", "i ", "! ", "!!"][f.level] + (f.fresh ? "NEW: " : "") + f.title, r.w))
      Screen.text(r.x + 2, y + 1, Color.sub, Text.cut(f.text, r.w - 2))
    }
  }
  key(k) {
    if (k.name == "enter") {
      if (!_w.engine.checks.running && _w.engine.discovery.rounds > 0) _w.engine.checks.start()
      return true
    }
    if (k.char == "a") {
      Sys.status(Color.ok, "%(_w.engine.checks.approve()) more devices are approved; a new one will stand out")
      return true
    }
    if (k.char == "y" && _w.engine.discovery.router != null) {
      _w.engine.checks.accept(_w.engine.discovery.router)
      return true
    }
    return _rows.key(k)
  }
}
