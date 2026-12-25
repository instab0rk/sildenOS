// What has happened on this network, the newest first.
import "silden" for Screen, Color, Text
import "Modules/Core/draw" for Rows
import "Modules/Core/store" for Events

class EventsTab {
  construct new(window) {
    _w = window
    _rows = Rows.new()
    _only = null
  }
  name { "EVENTS" }
  keys { "↑↓ scroll   A all   D devices   I internet   E security" }
  tick() {}
  draw(r) {
    var l = Events.list.where {|e| _only == null || e[1] == _only }.toList
    _rows.fit(l.count, r.h)
    if (l.count == 0) Screen.text(r.x, r.y, Color.sub, "nothing yet")
    for (i in _rows.top...l.count.min(_rows.top + r.h)) {
      var e = l[l.count - 1 - i]
      var c = {"device": Color.pc, "internet": Color.gw, "security": Color.bad, "speed": Color.ok}[e[1]] || Color.text
      Screen.text(r.x, r.y + i - _rows.top, Color.sub, Text.left(e[0], 21) + Color.ink(c) + Text.left(e[1], 10) + Color.ink(Color.text) + Text.cut(e.count > 2 ? e[2] : "", r.w - 32))
    }
  }
  key(k) {
    if (k.isChar && "adie".contains(k.char)) {
      _only = {"a": null, "d": "device", "i": "internet", "e": "security"}[k.char]
      return true
    }
    return _rows.key(k)
  }
}
