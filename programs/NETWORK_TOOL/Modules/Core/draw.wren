// Drawing that several pages share.
import "silden" for Screen, Color, Text

class Draw {
  static levels { [" ", "▁", "▂", "▃", "▄", "▅", "▆", "▇", "█"] }

  // the last values of a list as columns, h lines high; null = no answer (a red mark at the bottom)
  static graph(x, y, w, h, values, top, color) {
    var from = (values.count - w).max(0)
    var col = x + w - (values.count - from)
    var marks = levels
    for (i in from...values.count) {
      var v = values[i]
      if (v == null) {
        Screen.put(col, y + h - 1, "×", Color.bad, Color.back)
      } else {
        var e = (v * h * 8 / top).ceil.max(1).min(h * 8)
        for (r in 0...h) {
          var part = (e - r * 8).max(0).min(8)
          if (part == 0) break
          Screen.put(col, y + h - 1 - r, marks[part], color, Color.back)
        }
      }
      col = col + 1
    }
  }

  static meter(x, y, w, part, color) {
    var on = (w * part + 0.5).floor.max(0).min(w)
    if (on > 0) Screen.fill(x, y, on, 1, "█", color, Color.back)
    if (on < w) Screen.fill(x + on, y, w - on, 1, "░", Color.line, Color.back)
  }

  static head(x, y, w, s) { Screen.text(x, y, Color.sub, Text.cut(s, w)) }
  static pair(x, y, w, name, value) { pair(x, y, w, name, value, Color.text) }
  static pair(x, y, w, name, value, color) {
    Screen.text(x, y, Color.sub, Text.left(name, 13))
    Screen.text(x + 14, y, color, Text.cut(value, w - 14))
  }
  static ms(v) { v == null ? "-" : (v < 10 ? "%((v * 10).round / 10)" : "%(v.round)") + " ms" }
  static nice(top) {                                  // a round number for the top of a graph
    for (n in [5, 10, 20, 50, 100, 200, 500, 1000, 2000, 5000]) if (top <= n) return n
    return 10000
  }
  static speed(bits) { bits == null ? "-" : (bits >= 1000000000 ? "%((bits / 10000000).round / 100) Gbit/s" : (bits >= 10000000 ? "%((bits / 1000000).round) Mbit/s" : "%((bits / 100000).round / 10) Mbit/s")) }
}

// A line to type in: ask.start("Label", "text") {|answer| ... }
class Ask {
  construct new() { _on = false }
  on { _on }
  start(label, text, fn) {
    _on = true
    _label = label
    _text = text
    _fn = fn
  }
  draw(x, y, w) {
    Screen.fill(x, y, w, 1, " ", Color.text, Color.node)
    Screen.text(x + 1, y, Color.hi, Color.node, _label + ": " + Color.ink(Color.text) + Text.tail(_text, w - _label.count - 6) + "█")
  }
  key(k) {
    if (k.name == "escape") {
      _on = false
    } else if (k.name == "enter") {
      _on = false
      _fn.call(_text.trim())
    } else if (k.name == "backspace") {
      _text = Text.cut(_text, _text.count - 1)
    } else if (k.ctrl && k.char == "u") {
      _text = ""
    } else if (k.isChar && !k.ctrl && !k.alt) {
      _text = _text + k.char
    }
    return true
  }
}

// A list with a chosen line that scrolls.
class Rows {
  construct new() {
    _at = 0
    _top = 0
  }
  at { _at }
  at=(v) { _at = v }
  top { _top }
  fit(count, h) {
    _at = _at.min(count - 1).max(0)
    if (_at < _top) _top = _at
    if (_at >= _top + h) _top = _at - h + 1
    _top = _top.min((count - h).max(0)).max(0)
    _h = h
    _count = count
  }
  key(k) {
    if (_h == null) return false
    var d = {"up": -1, "down": 1, "pageup": -_h, "pagedown": _h, "home": -100000, "end": 100000, "wheelup": -3, "wheeldown": 3}[k.name]
    if (d == null) return false
    _at = (_at + d).min(_count - 1).max(0)
    return true
  }
}
