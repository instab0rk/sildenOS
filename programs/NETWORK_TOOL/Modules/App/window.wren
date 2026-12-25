// The window: a row of pages, the address line, and the page itself.
import "silden" for Screen, Sys, Color, Rect, Text
import "Modules/App/engine" for Engine
import "Modules/Core/draw" for Ask, Draw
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

class Window {
  construct new() {
    _engine = Engine.new()
    _ask = Ask.new()
    _pages = [TopologyTab.new(this), DevicesTab.new(this), PingTab.new(this), PathTab.new(this), WifiTab.new(this), SpeedTab.new(this), HealthTab.new(this), SecurityTab.new(this), ToolsTab.new(this), EventsTab.new(this)]
    _at = 0
  }
  engine { _engine }
  ask { _ask }
  page(name) { _pages.where {|p| p.name == name }.toList[0] }
  go(name) {
    for (i in 0..._pages.count) if (_pages[i].name == name) _at = i
  }
  tick() {
    _engine.tick()
    for (p in _pages) p.tick()
  }
  save() { _engine.save() }

  draw(v) {
    Screen.clear(v)
    var x = v.x + 1
    for (i in 0..._pages.count) {
      var on = i == _at
      var from = x
      x = Screen.text(x, v.y, on ? Color.back : Color.sub, on ? Color.hi : Color.back, " %((i + 1) % 10) %(_pages[i].name) ") + 1
      Screen.hotspot(from, v.y, x - from, 1, "%((i + 1) % 10)")
      if (x > v.right - 10) break
    }
    // the address line
    var e = _engine
    var state = e.monitor.state
    var color = {"ok": Color.ok, "checking": Color.sub}[state] || Color.bad
    var words = {"ok": "● internet works", "checking": "○ checking", "router": "● the router does not answer", "internet": "● no internet", "no network": "○ no network"}[state]
    Screen.fill(v.x, v.y + 1, v.w, 1, " ", Color.text, Color.node)
    if (!e.online) {
      Screen.text(v.x + 1, v.y + 1, Color.gw, Color.node, "Not connected.  wifi connect  in the terminal joins a network.")
    } else {
      var s = Color.ink(Color.hi) + (e.name == "" ? "..." : e.name) + Color.ink(Color.text) + "  %(e.info.ip)  router %(e.info.gateway)  " + Color.ink(color) + words + Color.ink(Color.sub) + "  " + e.discovery.state
      Screen.text(v.x + 1, v.y + 1, Color.text, Color.node, s)
    }
    var r = Rect.new(v.x + 1, v.y + 3, v.w - 2, v.h - 5)
    if (e.name != "" || _at == 8) _pages[_at].draw(r)
    if (_ask.on) {
      _ask.draw(v.x, v.bottom - 1, v.w)
    } else {
      Screen.text(v.x + 1, v.bottom - 1, Color.sub, Text.cut(_pages[_at].keys + "   1-9 0 ←→ pages   S settings", v.w - 2))
    }
  }

  key(k) {
    if (_ask.on) return k.isMouse ? true : _ask.key(k)
    if (_pages[_at].key(k)) return true
    if (k.isChar && !k.ctrl && !k.alt && "1234567890".contains(k.char)) {
      _at = (Num.fromString(k.char) + 9) % 10
      return true
    }
    if (k.name == "left" || k.name == "right") {
      _at = (_at + (k.name == "left" ? 9 : 1)) % 10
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
