// The window: a row of pages, the address line, and the page itself.
import "silden" for Screen, Sys, Color, Rect, Text
import "Modules/App/engine" for Engine
import "Modules/Core/draw" for Ask, Draw, Scroll
import "Modules/Core/store" for Store
import "Modules/Tabs/topology" for TopologyTab
import "Modules/Tabs/devices" for DevicesTab
import "Modules/Tabs/ping" for PingTab
import "Modules/Tabs/path" for PathTab
import "Modules/Tabs/wifi" for WifiTab
import "Modules/Tabs/speed" for SpeedTab
import "Modules/Tabs/health" for HealthTab
import "Modules/Tabs/security" for SecurityTab
import "Modules/Tabs/tools" for ToolsTab
import "Modules/Tabs/events" for EventsTab
import "Modules/Tabs/timeline" for TimelineTab
import "Modules/Tabs/card" for Card
import "Modules/Core/text" for Words

class Window {
  construct new() {
    _engine = Engine.new()
    _ask = Ask.new()
    _pages = [TopologyTab.new(this), DevicesTab.new(this), PingTab.new(this), PathTab.new(this), WifiTab.new(this), SpeedTab.new(this), HealthTab.new(this), SecurityTab.new(this), ToolsTab.new(this), EventsTab.new(this), TimelineTab.new(this)]
    _at = 0
    _helpAt = Scroll.new()
  }
  engine { _engine }
  ask { _ask }
  page(name) { _pages.where {|p| p.name == name }.toList[0] }
  go(name) {
    for (i in 0..._pages.count) if (_pages[i].name == name) _at = i
  }
  static keys { "1234567890t" }
  tick() {
    _engine.tick()
    for (p in _pages) p.tick()
  }
  save() { _engine.save() }

  // the device that the pages and the panel at the right are about
  device {
    var l = _engine.discovery.devices
    if (_device != null && l.contains(_device)) return _device
    var first = l.where {|d| d.online && !d.router && !d.own }.toList
    return first.count > 0 ? first[0] : (l.count > 0 ? l[0] : null)
  }
  device=(d) {
    if (d != _device) _panelTop = 0
    _device = d
  }
  panel { _panel }                                   // where it is told about; null when the screen is too narrow for it
  // for Tab in a line to type in
  names { _engine.discovery.devices.map {|d| d.ip }.toList }

  draw(v) {
    Screen.clear(v)
    _panel = Screen.panel
    // the pages
    var x = v.x + 1
    var y = v.y
    for (i in 0..._pages.count) {
      var on = i == _at
      var s = " %(Words.upper(Window.keys[i])) %(_pages[i].name) "
      if (x > v.x + 1 && x + s.count > v.right) {
        x = v.x + 1
        y = y + 1
      }
      Screen.hotspot(x, y, s.count, 1, Window.keys[i])
      x = Screen.text(x, y, on ? Color.back : Color.sub, on ? Color.hi : Color.back, s) + 1
    }
    // the address line
    var e = _engine
    var state = e.awake ? e.monitor.state : "off"
    var color = {"ok": Color.ok, "checking": Color.sub, "off": Color.sub}[state] || Color.bad
    var words = {"ok": "● internet works", "checking": "○ checking", "router": "● the router does not answer", "internet": "● no internet", "no network": "○ no network", "off": "○ nothing is watched yet"}[state]
    var parts = []
    if (!e.online) {
      parts.add([Color.gw, "Not connected.  wifi connect  in the terminal joins a network."])
    } else {
      parts.add([Color.hi, (e.name == "" ? "..." : e.name) + "  "])
      parts.add([Color.text, "%(e.info.ip)  "])
      parts.add([Color.text, "router %(e.info.gateway)  "])
      parts.add([color, words + "  "])
      parts.add([Color.sub, e.discovery.state + (e.discovery.state == "looking for devices" ? " %((e.discovery.progress * 100).floor)\%" : "") + (e.again ? ", again every %(Store.num("scan", 20)) s" : "")])
    }
    y = y + 1
    var button = e.scanning ? " scanning " : " R scan "
    var left = v.x + button.count + 2
    var place = Draw.place(parts, v.right - left - 1)
    var h = place.count == 0 ? 1 : place[-1][1] + 1
    Screen.fill(v.x, y, v.w, h, " ", Color.text, Color.node)
    Screen.text(v.x, y, Color.back, e.scanning ? Color.sub : Color.hi, button)
    Screen.hotspot(v.x, y, button.count, 1, "r")
    for (p in place) Screen.text(left + p[0], y + p[1], p[2], Color.node, p[3])
    y = y + h + 1
    // the keys, below
    var keys = Draw.place(_help == true ? [[Color.sub, "any key: back"]] : ("H keys   R scan   " + _pages[_at].keys).split("   ").map {|k| [Color.sub, k + "   "] }.toList, v.w - 2)
    var low = _ask.on ? _ask.height(v.w) : (keys[-1][1] + 1).min((v.h / 5).floor.max(1))
    if (_ask.on) {
      _ask.draw(v.x, v.bottom - low, v.w)
    } else {
      for (p in keys) if (p[1] < low) Screen.text(v.x + 1 + p[0], v.bottom - low + p[1], p[2], p[3])
    }
    var r = Rect.new(v.x + 1, y, v.w - 2, v.bottom - low - 1 - y)
    if (_help == true) {
      help_(r)
    } else if (e.name != "" || _at == 8) {
      _pages[_at].draw(r)
    }
    if (_panel != null) side_(_panel)
  }
  side_(p) {
    Screen.clear(p)
    Screen.box(p, Color.line, "DEVICE")
    var d = device
    var r = Rect.new(p.x + 2, p.y + 1, p.w - 4, p.h - 2)
    if (d == null) {
      var y = r.y + 1
      for (l in Words.wrap("Here is what is known about the chosen device, once there are some. Press R to look for them.", r.w)) {
        Screen.text(r.x, y, Color.sub, l)
        y = y + 1
      }
      return
    }
    _panelTop = Card.column(d, _engine, r, _panelTop || 0)
  }

  // the keys of every page
  help_(r) {
    var l = []
    for (i in -1..._pages.count) {
      var name = i < 0 ? "EVERYWHERE" : "%(Words.upper(Window.keys[i])) %(_pages[i].name)"
      for (t in Words.wrap((i < 0 ? "1 to 0 and T, or Tab: the pages   R scan the network   V scan again every minute, on or off   S settings   the wheel over the panel at the right scrolls it   H this list" : _pages[i].keys).replace("   ", " · "), (r.w - 15).min(120).max(10))) {
        l.add(Color.ink(Color.hi) + Text.left(name, 14) + Color.ink(Color.text) + t)
        name = ""
      }
      if (r.h > 34) l.add("")
    }
    _helpAt.each(r, l.count) {|i, y| Screen.text(r.x, y, Color.text, l[i]) }
  }

  key(k) {
    if (_ask.on) return k.isMouse ? true : _ask.key(k)
    if (_help == true) {
      if (_helpAt.key(k)) return true
      _help = false
      return true
    }
    if (_panel != null && (k.name == "wheelup" || k.name == "wheeldown") && Sys.mouseX >= _panel.x) {
      _panelTop = ((_panelTop || 0) + (k.name == "wheelup" ? -1 : 1) * Sys.scrollLines).max(0)
      return true
    }
    if (_pages[_at].key(k)) return true
    var plain = k.isChar && !k.ctrl && !k.alt
    if (plain && Window.keys.contains(k.char)) {
      _at = Window.keys.indexOf(k.char)
      return true
    }
    if (k.name == "left" || k.name == "right" || k.name == "tab") {
      _at = (_at + (k.name == "left" || k.shift ? _pages.count - 1 : 1)) % _pages.count
      return true
    }
    if (plain && "rR".contains(k.char)) {
      _engine.scan()
      return true
    }
    if (plain && "vV".contains(k.char)) {
      _engine.again = !_engine.again
      Sys.status(Color.text, _engine.again ? "NETWORK_TOOL scans again every %(Store.num("scan", 20)) seconds until V is pressed" : "NETWORK_TOOL only scans when R is pressed")
      return true
    }
    if (k.char == "h" || k.char == "?") {
      _helpAt.top = 0
      _help = true
      return true
    }
    if (k.char == "s" || k.char == "S") {
      Sys.edit(Store.settingsFile)
      Sys.status(Color.text, "Change what you like and save with Ctrl+S: the program starts again with it")
      return true
    }
    return false
  }
}
