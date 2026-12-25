// The tools: choose one, type what it needs, read what it says.
import "silden" for Screen, Color, Text, Sys, Rect
import "Modules/Core/draw" for Draw, Pages
import "Modules/Core/text" for Words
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
    _serial = 0
    _new = false
    _pages = Pages.new()
    Base.engine = window.engine
  }
  name { "TOOLS" }
  keys { "↑↓ choose   Enter use it   PgUp PgDn wheel: scroll   C clear   Esc stop" }
  tick() {
    if (_job != null && _job.tick()) _job = null
  }
  say_(s) {
    _lines.add(s)
    if (_lines.count > 600) _lines.removeAt(0)
    _serial = _serial + 1
    _new = true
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
    var rows = []
    for (i in 0..._tools.count) {
      var on = i == _at
      if (_tools[i].count == 1) {
        rows.add([i, Color.sub, Color.back, _tools[i][0]])
      } else {
        for (l in Words.wrap(_tools[i][0], 22)) rows.add([i, on ? Color.back : Color.text, on ? Color.hi : Color.back, Text.left("  " + l, 24)])
      }
    }
    _which = rows
    if (_seen != _at) {                              // the chosen one stays in sight
      _seen = _at
      for (i in 0...rows.count) if (rows[i][0] == _at) {
        if (i < _top + 1) _top = (i - 1).max(0)
        if (i >= _top + r.h - 2) _top = i - r.h + 3
      }
    }
    _top = _top.min((rows.count - r.h + 2).max(0))
    _r = r
    for (i in _top...rows.count.min(_top + r.h - 2)) Screen.text(r.x, r.y + i - _top, rows[i][1], rows[i][2], rows[i][3])
    Screen.text(r.x, r.bottom - 1, Color.sub, _job == null ? "" : "working ...")
    var x = r.x + 27
    var w = r.w - 28
    if (_lines.count == 0) {
      Draw.flow(x, r.y, w, [[Color.sub, "%(_tools[_at][0]): %(_tools[_at][1] == "" ? "Enter starts it" : _tools[_at][1])"]])
      return
    }
    var o = Rect.new(x, r.y, w, r.h)
    if (_new) _pages.scroll.top = 1000000            // to the end
    _new = false
    _pages.draw(o, _serial) { _lines.map {|l| [l.startsWith("  ! ") ? Color.gw : (l.startsWith("  ") ? Color.text : Color.hi), l] }.toList }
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
    } else if ((k.name == "wheelup" || k.name == "wheeldown") && _r != null && Sys.mouseX < _r.x + 26) {
      _top = (_top + (k.name == "wheelup" ? -1 : 1) * Sys.scrollLines).max(0)
    } else if (["pageup", "pagedown", "wheelup", "wheeldown", "home", "end"].contains(k.name)) {
      if (_lines.count > 0) _pages.key(k)
    } else if (k.name == "click") {
      var i = _r == null ? -1 : _top + Sys.mouseY - _r.y
      if (_r != null && Sys.mouseX < _r.x + 26 && i >= 0 && i < _which.count && _tools[_which[i][0]].count > 1) _at = _which[i][0]
    } else if (k.name == "escape") {
      if (_job != null) say_("  stopped")
      _job = null
    } else if (k.char == "c") {
      _lines = []
      _serial = _serial + 1
    } else if (k.name == "enter" || k.name == "doubleclick") {
      var t = _tools[_at]
      if (t[1] == "") {
        start(t[0], "")
      } else {
        // the device that was looked at last is a good guess
        var d = _w.page("DEVICES").chosen
        var guess = d == null ? "" : ({"Port scan": d.ip, "SNMP": d.ip, "Wake a device": d.mac, "Who made it": d.mac}[t[0]] || "")
        _w.ask.start("%(t[0]): %(t[1])", _last[t[0]] || (t[2] == "" ? guess : t[2]), _w.names) {|s|
          if (s != "" || t[3].toString == "SeenTool") start(t[0], s)
        }
      }
    } else {
      return false
    }
    return true
  }
}
