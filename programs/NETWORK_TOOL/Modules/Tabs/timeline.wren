// Who was here when: a row for each device, a day from left to right.
import "silden" for Screen, Color, Text, Sys, Rect
import "Modules/Core/draw" for Draw, Rows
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
    var top = r.y + Draw.flow(r.x, r.y, r.w, [[Color.hi, (_back == 0 ? "Today, " : "") + date + "   "], [Color.sub, "█ here   "], [Color.sub, "░ away   "], [Color.sub, "empty: nobody looked"]]) + 1
    if (l.count == 0) {
      Draw.flow(r.x, top, r.w, [[Color.sub, "Nothing yet. Every scan (R) leaves a mark. V scans again every minute, for as long as the tool runs in the background. "], [Color.sub, "programs boot network_tool  in the terminal starts it with the PC."]])
      return
    }
    // as wide as fits: 4, 2 or 1 mark in a column
    var names = 26.min((r.w / 4).floor)
    var free = r.w - 1 - names - 18
    var step = free >= 288 ? 1 : (free >= 144 ? 2 : (free >= 96 ? 3 : (free >= 72 ? 4 : (free >= 48 ? 6 : 9))))
    var w = Presence.slots / step
    var x = r.x + names + 1
    for (h in 0...8) Screen.text(x + (h * w / 8).floor, top, Color.sub, "%(Text.two(h * 3))")
    Screen.text(x + w + 2, top, Color.sub, "HERE    GONE")
    var rows = []
    for (d in l) {
      var row = m[d.mac]
      var s = ""
      // pieces that are alike get one colour
      var last = null
      for (c in 0...w) {
        var v = 0
        for (j in 0...step) v = v.max(row[c * step + j] == "#" ? 2 : (row[c * step + j] == "." ? 1 : 0))
        if (v != last) s = s + Color.ink(v == 2 ? (d.router ? Color.gw : Color.ok) : Color.line)
        last = v
        s = s + (v == 2 ? "█" : (v == 1 ? "░" : " "))
      }
      var t = Presence.sum(row)
      var some = t[0] + t[1] > 0
      var lines = Draw.row([[d.online ? Color.text : Color.sub, d.title]], [names])
      lines[0] = lines[0] + " " + s + "  " + Color.ink(t[2] > 5 ? Color.gw : Color.text) + (some ? Text.left("%((t[0] * 100 / (t[0] + t[1])).round)\%", 8) + "%(t[2])" : "")
      rows.add(lines)
    }
    _list = l
    if (l.contains(_w.device)) _rows.at = l.indexOf(_w.device)
    _rows.draw(Rect.new(r.x, top + 1, r.w - 1, r.bottom - top - 1), rows)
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
    if (!_rows.key(k)) return false
    if (_list != null && _rows.at < _list.count) _w.device = _list[_rows.at]
    return true
  }
}
