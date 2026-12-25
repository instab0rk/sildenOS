// Drawing that several pages share.
import "silden" for Screen, Color, Text, Sys, Rect
import "Modules/Core/text" for Words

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

  // pieces of text, [colour, text], one after the other; one that does not fit goes to the next line, and a long one is wrapped.
  // place: where they go, as [x, line, colour, text]; flow draws them. Both from (0, 0) or (x, y), at most w wide
  static place(parts, w) {
    var l = []
    var x = 0
    var y = 0
    for (p in parts) {
      var n = p[1].count
      if (x > 0 && x + p[1].trimEnd().count > w) {
        x = 0
        y = y + 1
      }
      var t = x == 0 && y > 0 ? p[1].trimStart() : p[1]
      if (t.count <= w) {
        if (t != "") l.add([x, y, p[0], t])
        x = x + t.count
      } else {
        for (part in Words.wrap(t, w)) {
          l.add([0, y, p[0], part])
          x = part.count
          y = y + 1
        }
        y = y - 1
      }
    }
    return l
  }
  static flow(x, y, w, parts) {                      // how many lines it took
    var l = place(parts, w)
    for (p in l) Screen.text(x + p[0], y + p[1], p[2], p[3])
    return l.count == 0 ? 0 : l[-1][1] + 1
  }
  // a row of a table: cells are [colour, text], widths below 0 are set to the right. As many lines as the longest cell needs
  static row(cells, widths) {
    var parts = []
    var h = 1
    for (i in 0...cells.count) {
      var t = Words.wrap(cells[i][1], widths[i].abs.max(1))
      parts.add(t)
      h = h.max(t.count)
    }
    var l = []
    for (y in 0...h) {
      var s = ""
      for (i in 0...cells.count) {
        var t = y < parts[i].count ? parts[i][y] : ""
        s = s + Color.ink(cells[i][0]) + (widths[i] < 0 ? Text.right(t, -widths[i]) : Text.left(t, widths[i]))
      }
      l.add(s)
    }
    return l
  }
  static bar(w, part, color) {                       // a meter as text
    var on = (w * part + 0.5).floor.max(0).min(w)
    return Color.ink(color) + "█" * on + Color.ink(Color.line) + "░" * (w - on)
  }
  // one of the h lines of a graph, the top one is 0
  static graphLine(x, y, w, h, line, values, top, color) {
    var from = (values.count - w).max(0)
    var r = h - 1 - line
    for (i in from...values.count) {
      var v = values[i]
      if (v == null) {
        if (r == 0) Screen.put(x + i - from, y, "×", Color.bad, Color.back)
      } else {
        var part = ((v * h * 8 / top).ceil.max(1).min(h * 8) - r * 8).max(0).min(8)
        if (part > 0) Screen.put(x + i - from, y, levels[part], color, Color.back)
      }
    }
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

// A line to type in: ask.start("Label", "text") {|answer| ... }. Tab completes the last word from  words, if there are some.
class Ask {
  construct new() { _on = false }
  on { _on }
  start(label, text, fn) {
    _on = true
    _label = label
    _text = text
    _fn = fn
    _words = []
  }
  start(label, text, words, fn) {
    start(label, text, fn)
    _words = words
  }
  lines_(w) { Words.wrap(_label + ": ", w).count > 1 ? Words.wrap(_label + ":", w) : [] }
  height(w) { lines_(w - 2).count + 1 }
  draw(x, y, w) {
    var l = lines_(w - 2)
    Screen.fill(x, y, w, l.count + 1, " ", Color.text, Color.node)
    for (i in 0...l.count) Screen.text(x + 1, y + i, Color.hi, Color.node, l[i])
    var label = l.count > 0 ? "" : _label + ": "
    Screen.text(x + 1, y + l.count, Color.hi, Color.node, label + Color.ink(Color.text) + Text.tail(_text, w - label.count - 4) + "█")
  }
  complete_() {
    var before = _text.split(" ")
    var word = Words.lower(before.removeAt(-1))
    var l = _words.where {|x| Words.lower(x).startsWith(word) }.toList
    if (l.count == 0) return
    var same = l[0]
    for (x in l) while (!Words.lower(x).startsWith(Words.lower(same))) same = Text.cut(same, same.count - 1)
    before.add(same)
    _text = before.join(" ")
    if (l.count > 1) Sys.status(Color.text, l.take(12).join("  "))
  }
  key(k) {
    if (k.name == "escape") {
      _on = false
    } else if (k.name == "enter") {
      _on = false
      _fn.call(_text.trim())
    } else if (k.name == "tab") {
      complete_()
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

// A part of the page that scrolls like a web page: by pixels, under fingers, with the wheel and with keys.
class Scroll {
  construct new() {
    _top = 0
    _lines = 0
  }
  top { _top }
  top=(v) {
    _top = v
    _goal = null
  }
  most_ { _r == null ? 0 : (_lines - _r.h).max(0) }
  // draw everything between begin and end with its line in the whole, at y(line), when shows(line)
  begin(r, lines) {
    _r = r
    _lines = lines
    _top = _top.min(most_).max(0)
    if (r.h > 0 && r.w > 0) Screen.scrollBegin(r.x, r.y, r.w, r.h, _top, lines)
  }
  end() { Screen.scrollEnd() }
  shows(line) { _r.h > 0 && line >= _top - 1 && line <= _top + _r.h }
  y(line) { _r.y + line - _top }
  each(r, lines, fn) {
    begin(r, lines)
    if (r.h > 0) for (i in (_top - 1).max(0)...lines.min(_top + r.h + 1)) fn.call(i, y(i))
    end()
    more_(r)
  }
  more_(r) {                                         // how far down this is, on the edge at the right
    if (most_ == 0 || r.h < 3) return
    var size = (r.h * r.h / _lines).ceil.max(1)
    var at = ((r.h - size) * _top / most_).round
    for (i in 0...r.h) Screen.put(r.right, r.y + i, i >= at && i < at + size ? "┃" : "│", i >= at && i < at + size ? Color.sub : Color.line, Color.back)
  }
  // where it is or on its way to
  at_ { _goal != null && _goal != _top && Sys.ticks - _since < 700 ? _goal : _top }
  to(line) {
    line = line.min(most_).max(0)
    _goal = line
    _since = Sys.ticks
    if (line != _top && !Screen.scrollTo(line)) _top = line
  }
  // so that the lines from a to b can be seen
  show(a, b) {
    if (_r == null) return
    if (a < at_) {
      to(a)
    } else if (b >= at_ + _r.h) {
      to((b - _r.h + 1).min(a))
    }
  }
  // the line under the mouse, or null
  hit {
    if (_r == null || Sys.mouseX < _r.x || Sys.mouseX >= _r.right || Sys.mouseY < _r.y || Sys.mouseY >= _r.bottom) return null
    return _top + Sys.mouseY - _r.y
  }
  wheel(k) {
    if (k.name != "wheelup" && k.name != "wheeldown") return false
    _top = (_top + (k.name == "wheelup" ? -1 : 1) * Sys.scrollLines).min(most_).max(0)
    return true
  }
  key(k) {
    if (_r == null) return false
    if (wheel(k)) return true
    var d = {"up": -2, "down": 2, "pageup": 2 - _r.h, "pagedown": _r.h - 2, "home": -100000, "end": 100000}[k.name]
    if (d == null) return false
    to(at_ + d)
    return true
  }
}

// A list with a chosen row. A row is a list of lines of text (Draw.row), so that nothing has to be cut.
class Rows {
  construct new() {
    _at = 0
    _from = [0]
    _scroll = Scroll.new()
  }
  at { _at }
  at=(v) {
    if (v == _at) return
    _at = v
    _follow = true
  }
  draw(r, rows) { draw(r, rows) {|i, line, y| null } }
  // more: draws something on top of a line of a row
  draw(r, rows, more) {
    _from = [0]
    var lines = []
    for (i in 0...rows.count) {
      for (l in rows[i]) lines.add([i, l])
      _from.add(lines.count)
    }
    _count = rows.count
    _at = _at.min(_count - 1).max(0)
    if (_follow == true && _count > 0) {             // chosen from elsewhere: there at once
      _follow = false
      if (_from[_at] < _scroll.top || _from[_at + 1] > _scroll.top + r.h) _scroll.top = (_from[_at] - (r.h / 3).floor).max(0)
    }
    _scroll.each(r, lines.count) {|i, y|
      var on = lines[i][0] == _at
      if (on) Screen.fill(r.x, y, r.w, 1, " ", Color.text, Color.node)
      Screen.text(r.x, y, Color.text, on ? Color.node : Color.back, lines[i][1])
      more.call(lines[i][0], i - _from[lines[i][0]], y)
    }
  }
  // up and down choose, a click too; the wheel and fingers scroll and leave the chosen one alone
  key(k) {
    if (_count == null || _count == 0) return false
    if (_scroll.wheel(k)) return true
    if (k.name == "click" || k.name == "doubleclick") {
      var l = _scroll.hit
      if (l == null || l >= _from[-1]) return false
      for (i in 0..._count) if (l >= _from[i] && l < _from[i + 1]) _at = i
      return k.name == "click"
    }
    var d = {"up": -1, "down": 1, "pageup": -10, "pagedown": 10, "home": -100000, "end": 100000}[k.name]
    if (d == null) return false
    _at = (_at + d).min(_count - 1).max(0)
    _scroll.show(_from[_at], _from[_at + 1] - 1)
    return true
  }
}

// Text that scrolls: lines of [colour, text], wrapped to fit. It is laid out anew only when  version  changes.
class Pages {
  construct new() { _scroll = Scroll.new() }
  scroll { _scroll }
  draw(r, version, fn) {
    var v = "%(version) %(r.w)"
    if (_version != v) {
      _version = v
      _lines = []
      for (l in fn.call()) for (s in Words.fold(l[1], r.w)) _lines.add([l[0], s])
    }
    _scroll.each(r, _lines.count) {|i, y| Screen.text(r.x, y, _lines[i][0], _lines[i][1]) }
  }
  key(k) { _scroll.key(k) }
}
