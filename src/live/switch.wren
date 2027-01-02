// Alt+Tab: all windows, on all screens and workspaces, the one used last first, and where they are. Tab goes on while Alt is held; letting go of Alt goes to the
// chosen one (kbd.c sends Enter then). A click does too. The windows come from tiles.c (Sys.windows).
import "silden" for Screen, Sys, Color, Text, Rect, Screens, Windows, Window, Later

class SwitchWindow is Window {
  construct new() { super() }
  open(text) {
    _all = Sys.windows.sort {|a, b| a[9] > b[9] }
    _sel = _all.count < 2 ? 0 : (text == "back" ? _all.count - 1 : 1)
    _top = 0
    _maps = []
    _screens = Screens.all
  }
  static how(w, screens) {
    var s = screens.count > 1 ? "screen %(w[2] + 1), " : ""
    return s + "workspace %(w[3])" + ["", ", behind another one", "", ", in front", ", in front"][w[4]]
  }
  // a small picture of a screen with the windows of one workspace
  map(r, screen, space, chosen) {
    Screen.box(r.x, r.y, r.w, r.h, Color.line, Color.node, "%(screen + 1): workspace %(space)")
    var inside = Rect.new(r.x + 1, r.y + 1, r.w - 2, r.h - 2)
    var here = _all.where {|w| w[2] == screen && w[3] == space }.toList
    // who is behind is drawn first, and the chosen one last
    here = here.where {|w| w != chosen && w[4] < 2 }.toList + here.where {|w| w != chosen && w[4] >= 2 }.toList + here.where {|w| w == chosen }.toList
    for (w in here) {
      var x = inside.x + (w[5].max(0) * inside.w / 1000).floor
      var y = inside.y + (w[6].max(0) * inside.h / 1000).floor
      var x2 = (inside.x + ((w[5] + w[7]) * inside.w / 1000).round).min(inside.right)
      var y2 = (inside.y + ((w[6] + w[8]) * inside.h / 1000).round).min(inside.bottom)
      if (x2 - x < 2 || y2 - y < 1) continue
      var on = w == chosen
      Screen.fill(x, y, x2 - x - (x2 < inside.right ? 1 : 0), y2 - y, " ", Color.text, on ? Color.text : Color.input)
      Screen.text(x, y, on ? Color.back : Color.text, on ? Color.text : Color.input, Text.cut(w[0], x2 - x - 1))
    }
    _maps.add([r, screen, space])
  }
  draw(view) {
    _maps = []
    var w = (Screen.cols - 4).min(110)
    var mh = 9
    var rows = _all.count.min((Screen.rows - mh - 9).max(3))
    _rows = rows
    if (_sel < _top) _top = _sel
    if (_sel >= _top + rows) _top = _sel - rows + 1
    var r = frame((Screen.cols - w) / 2, (Screen.rows - rows - mh - 7) / 2, w, rows + mh + 6, "WINDOWS")
    if (_all.count == 0) {
      Screen.text(r.x + 3, r.y + 2, Color.sub, Color.node, "No window is open")
      return
    }
    for (i in 0...rows) {
      var v = _all[_top + i]
      var on = _top + i == _sel
      var bg = on ? Color.input : Color.node
      var say = SwitchWindow.how(v, _screens)
      Screen.fill(r.x + 1, r.y + 2 + i, w - 2, 1, " ", Color.text, bg)
      Screen.text(r.x + 3, r.y + 2 + i, on ? Color.hi : Color.text, bg, (on ? "> " : "  ") + Text.cut(v[0], w - say.count - 10))
      Screen.text(r.right - 3 - say.count, r.y + 2 + i, v[4] == 1 ? Color.gw : Color.sub, bg, say)
    }
    var c = _all[_sel]
    var n = _screens.count.max(1)
    var mw = ((w - 4) / n).floor.min(52)
    for (i in 0...n) {
      var space = c[2] == i ? c[3] : 1
      if (c[2] != i) for (v in _all) if (v[2] == i && v[4] > 0) space = v[3]
      map(Rect.new(r.x + 2 + i * mw, r.y + 3 + rows, mw - 1, mh), i, space, c)
    }
    Screen.text(r.x + 3, r.bottom - 2, Color.sub, Color.node, Text.cut("Tab the next one   Shift+Tab back   let go of Alt, or Enter: go there   Esc stay here", w - 6))
  }
  go(i) {
    if (i < 0 || i >= _all.count) return
    Windows.close()
    Later.run("windows go %(_all[i][1])")
  }
  key(k) {
    var n = _all.count
    if (k.name == "click" || k.name == "doubleclick") {
      if (!hit) return false
      var i = Sys.mouseY - rect.y - 2
      if (i >= 0 && i < _rows) {
        go(_top + i)
      } else {
        // on a map: the window that is there
        for (m in _maps) {
          if (!Window.hit(m[0])) continue
          var x = (Sys.mouseX - m[0].x - 0.5) * 1000 / (m[0].w - 2)
          var y = (Sys.mouseY - m[0].y - 0.5) * 1000 / (m[0].h - 2)
          var best = -1
          for (j in 0...n) {
            var v = _all[j]
            if (v[2] == m[1] && v[3] == m[2] && v[4] != 1 && x >= v[5] && x < v[5] + v[7] && y >= v[6] && y < v[6] + v[8]) best = j
          }
          go(best)
          break
        }
      }
    } else if (k.name == "enter") {
      if (n == 0) Windows.close() else go(_sel)
    } else if (n > 0 && ((k.name == "tab" && !k.shift) || k.name == "down" || k.name == "right" || k.name == "wheeldown")) {
      _sel = (_sel + 1) % n
    } else if (n > 0 && (k.name == "tab" || k.name == "up" || k.name == "left" || k.name == "wheelup")) {
      _sel = (_sel + n - 1) % n
    } else {
      return false
    }
    return true
  }
}

Windows.add("switch", SwitchWindow.new())
