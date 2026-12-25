// The Wi-Fi networks around, how strong they are, and which channels are crowded.
import "silden" for Screen, Color, Text, Net, Sys
import "Modules/Core/draw" for Draw, Rows

class WifiTab {
  construct new(window) {
    _w = window
    _rows = Rows.new()
  }
  name { "WI-FI" }
  keys { "↑↓ choose   R listen again (takes 3 s)" }
  tick() {}
  color_(s) { s > -60 ? Color.ok : (s > -73 ? Color.gw : Color.bad) }
  draw(r) {
    var l = Net.wifi
    if (l.count == 0) {
      Screen.text(r.x, r.y + 1, Color.sub, "No Wi-Fi networks heard. This PC uses a cable, or its Wi-Fi is off (wifi on).")
      return
    }
    var ours = null
    for (w in l) if (w.connected) ours = w
    var y = r.y
    if (ours != null) {
      var g = _w.engine.signal
      Screen.text(r.x, y, Color.hi, "%(ours.name)" + Color.ink(Color.sub) + "  channel %(ours.channel)  %(ours.security)  " + Color.ink(color_(ours.signal)) + "%(ours.signal) dBm" + Color.ink(Color.sub) + (ours.signal > -60 ? "  very good" : (ours.signal > -73 ? "  good enough" : "  weak")))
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
    Screen.text(r.x, y, Color.sub, Text.cut("channels in use: " + ch.map {|c| "%(c) (%(use[c]))" }.join("  "), r.w))
    Screen.text(r.x, y + 1, Color.sub, "quietest on 2.4 GHz: " + Color.ink(Color.ok) + "%(best[0])")
    y = y + 3
    Draw.head(r.x, y, r.w, "  " + Text.left("NAME", 34) + Text.left("SIGNAL", 28) + Text.left("CHANNEL", 16) + Text.left("SECURITY", 10) + "ACCESS POINT")
    var h = r.bottom - y - 1
    _rows.fit(l.count, h)
    for (i in _rows.top...l.count.min(_rows.top + h)) {
      var w = l[i]
      var ry = y + 1 + i - _rows.top
      var on = i == _rows.at
      Screen.text(r.x, ry, w.connected ? Color.hi : (on ? Color.pc : Color.text), (on ? "► " : "  ") + Text.left(w.name == "" ? "(hidden)" : w.name, 34))
      Draw.meter(r.x + 36, ry, 14, ((w.signal + 95) / 60).max(0).min(1), color_(w.signal))
      Screen.text(r.x + 51, ry, Color.sub, Text.left("%(w.signal) dBm", 13) + Color.ink(Color.text) + Text.left("%(w.channel)  %(w.channel > 14 ? "5 GHz" : "2.4 GHz")", 16) + Color.ink(["open", "WEP", "WPA1"].contains(w.security) ? Color.bad : Color.ok) + Text.left(w.security, 10) + Color.ink(Color.sub) + w.bssid)
    }
  }
  key(k) {
    if (k.char == "r") {
      Sys.status(Color.text, "Listening ...")
      Net.wifiLook()
      Sys.status(Color.text, "%(Net.wifi.count) networks heard")
      return true
    }
    return _rows.key(k)
  }
}
