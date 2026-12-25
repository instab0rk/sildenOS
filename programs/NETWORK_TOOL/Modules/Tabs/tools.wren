// The tools: choose one, type what it needs, read what it says.
import "silden" for Screen, Color, Text, Sys
import "Modules/Tools/base" for Base
import "Modules/Tools/tools" for Tool

class ToolsTab {
  construct new(window) {
    _w = window
    _tools = Tool.all
    _at = 1
    _top = 0
    _lines = []
    _last = {}
    _back = 0
    Base.engine = window.engine
  }
  name { "TOOLS" }
  keys { "↑↓ choose   Enter use it   PgUp PgDn scroll   C clear   Esc stop" }
  tick() {
    if (_job != null && _job.tick()) _job = null
  }
  say_(s) {
    _lines.add(s)
    if (_lines.count > 600) _lines.removeAt(0)
    _back = 0
  }
  // uses a tool from the list
  start(name, text) {
    for (i in 0..._tools.count) if (_tools[i][0] == name) {
      _at = i
      _last[name] = text
      say_("%(name) %(text)")
      _job = _tools[i][3].new(text, Fn.new {|l| say_(l) })
    }
  }
  draw(r) {
    if (_at < _top + 1) _top = _at - 1
    if (_at >= _top + r.h - 2) _top = _at - r.h + 3
    _h = r.h
    for (i in _top..._tools.count.min(_top + r.h - 2)) {
      var on = i == _at
      if (_tools[i].count == 1) {
        Screen.text(r.x, r.y + i - _top, Color.sub, _tools[i][0])
      } else {
        Screen.text(r.x, r.y + i - _top, on ? Color.back : Color.text, on ? Color.hi : Color.back, Text.left("  " + _tools[i][0], 24))
      }
    }
    Screen.text(r.x, r.bottom - 1, Color.sub, Text.cut(_job == null ? "" : "working ...", 24))
    var x = r.x + 27
    var w = r.w - 27
    _back = _back.min((_lines.count - r.h).max(0))
    var from = (_lines.count - r.h - _back).max(0)
    if (_lines.count == 0) Screen.text(x, r.y, Color.sub, Text.cut("%(_tools[_at][0]): %(_tools[_at][1] == "" ? "Enter starts it" : _tools[_at][1])", w))
    for (i in from..._lines.count.min(from + r.h)) Screen.text(x, r.y + i - from, _lines[i].startsWith("  ! ") ? Color.gw : (_lines[i].startsWith("  ") ? Color.text : Color.hi), Text.cut(_lines[i], w))
  }
  step_(d) {
    _at = (_at + d + _tools.count) % _tools.count
    if (_tools[_at].count == 1) step_(d)
  }
  key(k) {
    if (k.name == "up") {
      step_(-1)
    } else if (k.name == "down") {
      step_(1)
    } else if (k.name == "pageup" || k.name == "wheelup") {
      _back = _back + (k.name == "pageup" ? (_h || 20) - 2 : 3)
    } else if (k.name == "pagedown" || k.name == "wheeldown") {
      _back = (_back - (k.name == "pagedown" ? (_h || 20) - 2 : 3)).max(0)
    } else if (k.name == "click") {
      var i = _top + Sys.mouseY - Screen.view.y - 3
      if (Sys.mouseX < Screen.view.x + 26 && i >= 0 && i < _tools.count && _tools[i].count > 1) _at = i
    } else if (k.name == "escape") {
      if (_job != null) say_("  stopped")
      _job = null
    } else if (k.char == "c") {
      _lines = []
    } else if (k.name == "enter" || k.name == "doubleclick") {
      var t = _tools[_at]
      if (t[1] == "") {
        start(t[0], "")
      } else {
        // the device that was looked at last is a good guess
        var d = _w.page("DEVICES").chosen
        var guess = d == null ? "" : ({"Port scan": d.ip, "SNMP": d.ip, "Wake a device": d.mac, "Who made it": d.mac}[t[0]] || "")
        _w.ask.start("%(t[0]): %(t[1])", _last[t[0]] || (t[2] == "" ? guess : t[2])) {|s|
          if (s != "" || t[3].toString == "SeenTool") start(t[0], s)
        }
      }
    } else {
      return false
    }
    return true
  }
}
