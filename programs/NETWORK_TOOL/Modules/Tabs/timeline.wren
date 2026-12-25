// Who was here when: a row for each device, a day from left to right.
import "silden" for Screen, Color, Text, Sys
import "Modules/Core/draw" for Rows
import "Modules/Network/presence" for Presence

class TimelineTab {
  construct new(window) {
    _w = window
    _rows = Rows.new()
    _back = 0
  }
  name { "TIMELINE" }
  keys { "↑↓ choose   Enter all about it   B the day before   N the day after" }
  tick() {}
  list_(m) {
    var l = []
    for (d in _w.engine.discovery.devices) if (m[d.mac] != null) l.add(d)
    return l
  }
  draw(r) {
    var p = _w.engine.presence
    if (_days == null || _back == 0) _days = [Sys.time.date]
    var date = _days[_back.min(_days.count - 1)]
    var m = p.day(date)
    var l = list_(m)
    Screen.text(r.x, r.y, Color.hi, (_back == 0 ? "Today, " : "") + date + Color.ink(Color.sub) + "   █ here   ░ away   empty: NETWORK_TOOL was not running")
    if (l.count == 0) {
      Screen.text(r.x, r.y + 2, Color.sub, "Nothing yet. Leave the tool running; it also starts with the PC after  programs boot network_tool  in the terminal.")
      return
    }
    // as wide as fits: 4, 2 or 1 mark in a column
    var names = 26.min((r.w / 4).floor)
    var free = r.w - names - 18
    var step = free >= 288 ? 1 : (free >= 144 ? 2 : (free >= 96 ? 3 : (free >= 72 ? 4 : 6)))
    var w = Presence.slots / step
    var x = r.x + names + 1
    for (h in 0...8) Screen.text(x + (h * w / 8).floor, r.y + 2, Color.sub, "%(Text.two(h * 3))")
    Screen.text(x + w + 2, r.y + 2, Color.sub, "HERE    GONE")
    _rows.fit(l.count, r.h - 4)
    for (i in _rows.top...l.count.min(_rows.top + r.h - 4)) {
      var d = l[i]
      var y = r.y + 3 + i - _rows.top
      var row = m[d.mac]
      var on = i == _rows.at
      Screen.text(r.x, y, on ? Color.hi : (d.online ? Color.text : Color.sub), (on ? "► " : "  ") + Text.left(d.title, names - 3))
      // pieces that are alike are drawn in one go
      var from = 0
      var last = null
      for (c in 0..w) {
        var s = c == w ? null : 0
        if (s != null) for (j in 0...step) s = s.max(row[c * step + j] == "#" ? 2 : (row[c * step + j] == "." ? 1 : 0))
        if (s != last) {
          if (last != null && last > 0) Screen.fill(x + from, y, c - from, 1, last == 2 ? "█" : "░", last == 2 ? (d.router ? Color.gw : Color.ok) : Color.line, Color.back)
          from = c
          last = s
        }
      }
      var t = Presence.sum(row)
      if (t[0] + t[1] > 0) Screen.text(x + w + 2, y, t[2] > 5 ? Color.gw : Color.text, Text.left("%((t[0] * 100 / (t[0] + t[1])).round)\%", 8) + "%(t[2])")
    }
  }
  key(k) {
    if (k.char == "b" || k.char == "n") {
      var p = _w.engine.presence
      _days = p.days
      _back = (_back + (k.char == "b" ? 1 : -1)).min(_days.count - 1).max(0)
      return true
    }
    if (k.name == "enter") {
      var l = _days == null ? [] : list_(_w.engine.presence.day(_days[_back.min(_days.count - 1)]))
      if (l.count == 0) return true
      _w.page("DEVICES").show(l[_rows.at.min(l.count - 1)])
      _w.go("DEVICES")
      return true
    }
    return _rows.key(k)
  }
}
