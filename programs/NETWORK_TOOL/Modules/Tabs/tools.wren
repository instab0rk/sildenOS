// The tools: choose one, type what it needs, read what it says.
import "silden" for Screen, Color, Text
import "Modules/Tools/tools" for Tool

class ToolsTab {
  construct new(window) {
    _w = window
    _tools = Tool.all
    _at = 0
    _lines = []
    _last = {}
  }
  name { "TOOLS" }
  keys { "↑↓ choose   Enter use it   C clear   Esc stop" }
  tick() {
    if (_job != null && _job.tick()) _job = null
  }
  say_(s) {
    _lines.add(s)
    if (_lines.count > 400) _lines.removeAt(0)
  }
  draw(r) {
    for (i in 0..._tools.count) {
      var on = i == _at
      Screen.text(r.x, r.y + i, on ? Color.back : Color.text, on ? Color.hi : Color.back, Text.left(" " + _tools[i][0], 24))
    }
    Screen.text(r.x, r.y + _tools.count + 1, Color.sub, Text.cut(_job == null ? "" : "working ...", 24))
    var x = r.x + 27
    var w = r.w - 27
    var from = (_lines.count - r.h).max(0)
    if (_lines.count == 0) Screen.text(x, r.y, Color.sub, Text.cut("%(_tools[_at][0]): %(_tools[_at][1])", w))
    for (i in from..._lines.count) Screen.text(x, r.y + i - from, _lines[i].startsWith("  ") ? Color.text : Color.hi, Text.cut(_lines[i], w))
  }
  key(k) {
    if (k.name == "up") {
      _at = (_at + _tools.count - 1) % _tools.count
    } else if (k.name == "down") {
      _at = (_at + 1) % _tools.count
    } else if (k.name == "escape") {
      _job = null
    } else if (k.char == "c") {
      _lines = []
    } else if (k.name == "enter") {
      var t = _tools[_at]
      _w.ask.start("%(t[0]): %(t[1])", _last[t[0]] || t[2]) {|s|
        if (s != "") {
          _last[t[0]] = s
          say_("%(t[0]) %(s)")
          _job = t[3].new(s, Fn.new {|l| say_(l) })
        }
      }
    } else {
      return false
    }
    return true
  }
}
