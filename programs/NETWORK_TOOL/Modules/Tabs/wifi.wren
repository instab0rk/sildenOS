// The Wi-Fi networks around, how strong they are, and which channels are crowded.
import "silden" for Screen, Color, Text, Net, Sys, Rect
import "Modules/Core/draw" for Draw, Rows

class WifiTab {
  construct new(window) {
    _w = window
    _rows = Rows.new()
  }
  name { "WI-FI" }
  keys { "↑↓ choose   L listen again (takes 3 s)" }
  tick() {}
  color_(s) { s > -60 ? Color.ok : (s > -73 ? Color.gw : Color.bad) }
  draw(r) {
    var l = Net.wifi
    if (l.count == 0) {
      Draw.flow(r.x, r.y + 1, r.w, [[Color.sub, "No Wi-Fi networks heard. This PC uses a cable, or its Wi-Fi is off (wifi on)."]])
      return
    }
    var ours = null
    for (w in l) if (w.connected) ours = w
    var y = r.y
    if (ours != null) {
      var g = _w.engine.signal
      y = y - 1 + Draw.flow(r.x, y, r.w, [[Color.hi, ours.name + "  "], [Color.sub, "channel %(ours.channel)  %(ours.security)  "], [color_(ours.signal), "%(ours.signal) dBm"], [Color.sub, (ours.signal > -60 ? "  very good" : (ours.signal > -73 ? "  good enough" : "  weak"))]])
      Draw.graph(r.x, y + 1, r.w.min(g.count.max(1)), 4, g.map {|v| (v + 95).max(1) }.toList, 65, color_(ours.signal))
      y = y + 6
    }
    // how many networks on each channel
    var use = {}
    for (w in l) use[w.channel] = (use[w.channel] || 0) + 1
    var best = null
    for (c in [1, 6, 11]) {
      var n = 0
      for (w in l) if (w.channel < 15 && (w.channel - c).abs < 5) n = n + 10.pow((w.signal + 95) / 30)
      if (best == null || n < best[1]) best = [c, n]
    }
    var ch = use.keys.toList
    ch.sort()
    var parts = [[Color.sub, "channels in use: "]]
    for (c in ch) parts.add([Color.sub, "%(c) (%(use[c]))  "])
    y = y - 1 + Draw.flow(r.x, y, r.w, parts)
    Screen.text(r.x, y + 1, Color.sub, "quietest on 2.4 GHz: " + Color.ink(Color.ok) + "%(best[0])")
    y = y + 3
    var wide = r.w - 1
    var name = (wide - 63).max(12)
    var full = wide >= 75
    var widths = full ? [2, name, 1, 14, 1, 8, 1, 12, 7, 17] : [2, name, 1, 8, 1, 12, 7]
    var pick = Fn.new {|l| full ? l : [l[0], l[1], l[2], l[5], l[6], l[7], l[8]] }
    var none = [Color.sub, ""]
    Screen.text(r.x, y, Color.sub, Draw.row(pick.call(["", "NAME", "", "SIGNAL", "", "", "", "CHANNEL", "", "ACCESS POINT"].map {|t| [Color.sub, t] }.toList), widths)[0])
    var rows = l.map {|w|
      var lines = Draw.row(pick.call([none, [w.connected ? Color.hi : Color.text, w.name == "" ? "(hidden)" : w.name], none, none, none, [Color.sub, "%(w.signal) dBm"], none, [Color.text, "%(w.channel)  %(w.channel > 14 ? "5 GHz" : "2.4 GHz")"], [["open", "WEP", "WPA1"].contains(w.security) ? Color.bad : Color.ok, w.security], [Color.sub, w.bssid]]), widths)
      return [lines, w]
    }.toList
    _rows.draw(Rect.new(r.x, y + 1, wide, r.bottom - y - 1), rows.map {|x| x[0] }.toList) {|i, line, ry|
      if (full && line == 0) Draw.meter(r.x + 3 + name, ry, 14, ((l[i].signal + 95) / 60).max(0).min(1), color_(l[i].signal))
    }
  }
  key(k) {
    if (k.char == "l") {
      Sys.status(Color.text, "Listening ...")
      Net.wifiLook()
      Sys.status(Color.text, "%(Net.wifi.count) networks heard")
      return true
    }
    return _rows.key(k)
  }
}
