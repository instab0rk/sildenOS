// What has happened on this network, the newest first.
import "silden" for Screen, Color, Rect
import "Modules/Core/draw" for Draw, Scroll
import "Modules/Core/store" for Events

class EventsTab {
  construct new(window) {
    _w = window
    _scroll = Scroll.new()
    _only = null
  }
  name { "EVENTS" }
  keys { "↑↓ PgUp PgDn wheel: scroll   A all   D devices   I internet   E security" }
  tick() {}
  draw(r) {
    var l = Events.list
    if (!l.any {|e| _only == null || e[1] == _only }) {
      Screen.text(r.x, r.y, Color.sub, "nothing yet")
      return
    }
    var v = "%(l.count) %(l[-1][0]) %(l[-1].count > 2 ? l[-1][2] : "") %(_only) %(r.w)"
    if (v != _version) {
      _version = v
      _lines = []
      for (i in l.count - 1..0) {
        var e = l[i]
        var c = {"device": Color.pc, "internet": Color.gw, "security": Color.bad, "speed": Color.ok}[e[1]] || Color.text
        if (_only == null || e[1] == _only) _lines.addAll(Draw.row([[Color.sub, e[0]], [c, e[1]], [Color.text, e.count > 2 ? e[2] : ""]], [21, 10, (r.w - 32).max(12)]))
      }
    }
    _scroll.each(Rect.new(r.x, r.y, r.w - 1, r.h), _lines.count) {|i, y| Screen.text(r.x, y, Color.text, _lines[i]) }
  }
  key(k) {
    if (k.isChar && "adie".contains(k.char)) {
      _only = {"a": null, "d": "device", "i": "internet", "e": "security"}[k.char]
      _scroll.top = 0
      return true
    }
    return _scroll.key(k)
  }
}
