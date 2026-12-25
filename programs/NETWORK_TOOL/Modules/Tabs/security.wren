// What the security checks found.
import "silden" for Color, Sys, Rect
import "Modules/Core/draw" for Draw, Pages

class SecurityTab {
  construct new(window) {
    _w = window
    _pages = Pages.new()
    _soon = false
  }
  name { "SECURITY" }
  keys { "Enter check now   ↑↓ PgUp PgDn wheel: scroll   A all devices here are mine   Y the router is new, that is right" }
  tick() {
    if (!_soon || _w.engine.scanning || _w.engine.discovery.rounds == 0) return
    _soon = false
    _w.engine.checks.start()
  }
  draw(r) {
    var c = _w.engine.checks
    if (c.running || _soon) {
      Draw.flow(r.x, r.y, r.w, [[Color.hi, _soon ? "First a scan, to know who is here ..." : "Checking the router, %(_w.engine.discovery.online - 1) devices and the way out ..."]])
      Draw.meter(r.x, r.y + 2, 40.min(r.w), _soon ? 0 : c.progress, Color.ok)
      return
    }
    if (c.when == "") {
      Draw.flow(r.x, r.y, r.w, [[Color.text, "Enter looks at the router, the open ports of every device, the name server, the Wi-Fi and the way out. "], [Color.sub, "It greets 60 ports on each device and logs in nowhere. Only do this on your own network."]])
      return
    }
    var g = c.grade
    var h = Draw.flow(r.x, r.y, r.w, [[Color.sub, "GRADE "], [g == "A" || g == "B" ? Color.ok : (g == "C" ? Color.gw : Color.bad), g], [Color.sub, "   %(c.score) of 100, %(c.when)   "], [Color.ok, c.gone.count == 0 ? "" : "put right since the last time: " + c.gone.join("; ")]])
    _pages.draw(Rect.new(r.x, r.y + h + 1, r.w - 1, r.h - h - 1), c.when + "%(c.list.count)") {
      var l = []
      for (f in c.list) {
        l.add([[Color.ok, Color.pc, Color.gw, Color.bad][f.level], ["● ", "i ", "! ", "!!"][f.level] + (f.fresh ? "NEW: " : "") + f.title])
        l.add([Color.sub, f.text == "" ? "" : "  " + f.text])
      }
      return l
    }
  }
  key(k) {
    if (k.name == "enter") {
      if (_w.engine.checks.running) return true
      _soon = true
      if (_w.engine.discovery.rounds == 0) _w.engine.scan()
      tick()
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
    return _pages.key(k)
  }
}
