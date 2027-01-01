// The tab SYSTEM: an overview of the PC, and SETTINGS, everything that can be changed while it runs, sorted. Also quick settings (Start+A) and the window
// for the screens (Start+Shift+M).
// Every setting is changed with the command that the terminal has for it, so the two always agree, and the command saves it. What it is now comes from
// the kernel (src/kernel/settings.c). The list of them is /src/config/settings.wren.
import "silden" for Screen, Sys, Color, Text, Rect, File, Programs, Commands, Term, Tabs, Timer, Setting, Screens, Windows, Window, Later
import "/src/config/settings" for Settings

// a bar of 20 parts
class Bar {
  static draw(x, y, value, most, color, back) {
    var n = (value * 20 / most).floor.max(1)
    for (i in 0...20) Screen.put(x + i, y, i < n ? "█" : "░", color, back)
  }
}

// The picture of the screens: how they stand. One can be taken with the pointer or a finger and let go on another side of another one.
class Picture {
  construct new() {
    _hold = null
    _boxes = []
    _at = 0
    _pick = 1
  }
  // which one the arrow keys move
  pick { _pick }
  pick=(i) { _pick = i }
  one(i, r, bg) {
    var s = _screens[i]
    if (_hold == i) bg = Color.input
    var f = s[4] ? Color.hi : (s[5] ? Color.text : Color.line)
    var w = r.w - 4
    Screen.fill(r.x, r.y, r.w, r.h, " ", Color.text, bg)
    Screen.box(r.x, r.y, r.w, r.h, f, bg, null)
    var lines = [(_screens.count > 2 ? "%(i + 1) " : "") + s[0]]
    if (r.h > 3) lines.add("%(s[1])x%(s[2])")
    if (r.h > 4) lines.add(!s[5] ? "dark" : (_screens.count < 2 ? "" : (Screens.split ? (s[3] ? "main screen" : "its own") : (Screens.shows == "both" ? "the same picture" : ""))))
    for (k in 0...lines.count) Screen.text(r.x + 2, r.y + 1 + k, k == 0 && f != Color.line ? f : (k == 2 ? (s[5] ? Color.ok : Color.line) : Color.sub), bg, Text.cut(lines[k], w))
    if (_screens.count > 2 && i == _pick) Screen.put(r.right - 2, r.y + 1, "◄", Color.hi, bg)
    if (r.h > 5 && s[5] && Screens.split) Screen.text(r.x + 2, r.bottom - 2, Color.sub, bg, Text.cut(s[8] == "TERMINAL" ? "TERMINALS" : s[8], w))
  }
  draw(r, bg) {
    _r = r
    _at = Sys.ticks
    _screens = Screens.all
    _boxes = []
    Screen.fill(r.x, r.y, r.w, r.h, " ", Color.text, bg)
    if (r.w < 20 || r.h < 5 || _screens.count == 0) return
    if (_pick >= _screens.count) _pick = _screens.count - 1
    var x0 = _screens.reduce(0) {|a, s| a.min(s[6]) }
    var y0 = _screens.reduce(0) {|a, s| a.min(s[7]) }
    var w = _screens.reduce(0) {|a, s| a.max(s[6] + s[1]) } - x0
    var h = _screens.reduce(0) {|a, s| a.max(s[7] + s[2]) } - y0
    var s = (w / r.w).floor.max((h / 2 / r.h).floor) + 1   // pixels to a column; a letter is twice as high as wide
    if (_screens.count < 2) s = s * 1.5
    var dx = r.x + ((r.w - w / s) / 2).floor
    var dy = r.y + ((r.h - h / 2 / s) / 2).floor
    for (z in _screens) {
      var x = ((z[6] - x0) / s).round
      var y = ((z[7] - y0) / 2 / s).round
      _boxes.add(Rect.new(dx + x, dy + y, (((z[6] - x0 + z[1]) / s).round - x).max(10), (((z[7] - y0 + z[2]) / 2 / s).round - y).max(3)))
    }
    if (_hold != null && _hold >= _boxes.count) _hold = null
    for (i in 0..._boxes.count) {
      if (i != _hold) one(i, _boxes[i], bg)
    }
    if (_hold != null) {
      var z = _boxes[_hold]
      one(_hold, Rect.new((Sys.mouseX - _dx).min(r.right - z.w).max(r.x), (Sys.mouseY - _dy).min(r.bottom - z.h).max(r.y), z.w, z.h), bg)
    }
  }
  static say(i, side, j) {
    var n = Screens.all.count
    var where = (side == "right" || side == "left" ? "to the " : "") + side
    Sys.log(n < 3 ? "screens: the monitor goes " + where : "screens: %(i + 1) goes " + where + (j == null ? "" : " of %(j + 1)"))
  }
  push(side) {
    say_(_pick, side)
    Screens.push(_pick, side)
  }
  say_(i, side) { Picture.say(i, side, null) }
  // the keys "drag" and "drop", and a click on one of them. true: that was for the picture
  key(k) {
    if (k.name == "drop") {
      if (_hold == null) return false
      var b = _boxes[_hold]
      var x = Sys.mouseX - _dx
      var y = Sys.mouseY - _dy
      var far = null
      var side = null
      var to = null
      // of all places beside another one, the nearest; a row counts like two columns
      for (j in 0..._boxes.count) {
        if (j == _hold) continue
        var o = _boxes[j]
        var mx = o.x + (o.w - b.w) / 2
        var my = o.y + (o.h - b.h) / 2
        for (p in [["right", o.right, my], ["left", o.x - b.w, my], ["above", mx, o.y - b.h], ["below", mx, o.bottom]]) {
          var d = (p[1] - x).abs + (p[2] - y).abs * 2
          if (far == null || d < far) {
            far = d
            side = p[0]
            to = j
          }
        }
      }
      var i = _hold
      _hold = null
      if (_boxes.count == 2 && i == 0) {               // of two, it is the monitor that is spoken of
        side = { "left": "right", "right": "left", "above": "below", "below": "above" }[side]
        i = 1
        to = 0
      }
      if (_boxes.count == 2 && side == Screens.side) return true
      Picture.say(i, side, to)
      Screens.place(i, side, to)
      return true
    }
    if (k.name != "drag") return false
    if (_hold != null) return true
    if (_boxes.count < 2 || Sys.ticks - _at > 1500) return false
    var i = under(Sys.dragX, Sys.dragY)
    if (i == null) return true
    _pick = i
    _hold = i
    _dx = Sys.dragX - _boxes[i].x
    _dy = Sys.dragY - _boxes[i].y
    return true
  }
  under(x, y) {
    for (i in 0..._boxes.count) {
      var b = _boxes[i]
      if (x >= b.x && y >= b.y && x < b.right && y < b.bottom) return i
    }
    return null
  }
}

class SystemTab {
  construct new() {
    _settings = false
    _group = 0
    _row = 0
    _top = 0
    _note = [Color.text, ""]
    _want = null                                      // a resolution that is chosen, but not used yet
    _keep = null                                      // one that is tried: [width, height, when it goes back, the old width, the old height]
    _picture = Picture.new()
  }
  show(group) {
    if (group == null) {
      _settings = false
    } else {
      _settings = true
      if (group >= 0) go(group)
      Settings.forget()
    }
    Sys.goTab("SYSTEM")
  }
  // the row of one of them, for the search
  point(id) {
    for (i in 0...items.count) {
      if (items[i].id == id || Text.lower(items[i].name) == id) _row = i
    }
  }
  go(group) {
    _group = group % 10
    _row = 0
    _top = 0
    clear()
    Settings.forget()
  }
  clear() {
    _want = null
    _note = [Color.text, ""]
  }
  items { Settings.group(_group) }
  item { items.count > _row ? items[_row] : null }

  draw(v) {
    Screen.clear(v)
    var x = v.x + 2
    var e = Screen.text(x, v.y + 1, _settings ? Color.text : Color.back, _settings ? Color.back : Color.text, " OVERVIEW ")
    _overAt = Rect.new(x, v.y + 1, e - x, 1)
    x = e + 1
    e = Screen.text(x, v.y + 1, _settings ? Color.back : Color.text, _settings ? Color.text : Color.back, " SETTINGS ")
    _setAt = Rect.new(x, v.y + 1, e - x, 1)
    if (_settings) settings(v) else overview(v)
  }

  overview(v) {
    var mb = 1048576
    var up = (Sys.ticks / 60000).floor
    var lines = [["SYSTEM", "sildenOS %(Sys.version), snapshot %(Sys.snapshot)"], ["RUNNING", "%((up / 60).floor):%(Text.two(up % 60)) hours"], null,
      ["PROCESSOR", Text.cut(Sys.cpu, 60)], ["LOAD", "%(Sys.cpuUsage)\% now, %(Sys.cpusBusy) of %(Sys.cpus) threads busy"]]
    var heat = Sys.temperature
    if (heat != null) lines.add(["HEAT", "%(heat)°C" + (Sys.fanSpeed == null ? "" : ", fan %(Sys.fanSpeed) turns a minute")])
    lines.add(["MEMORY", "%((Sys.memTotal / mb).floor) MB, %((Sys.memUsed / mb).floor) MB in use by sildenOS"])
    lines.add(["DISK", "%((Sys.diskFree / mb).floor) MB free of %((Sys.diskTotal / mb).floor) MB" + (Sys.readonly ? ", read-only" : "")])
    lines.add(null)
    lines.add(["SCREEN", "%(Screen.width)x%(Screen.height), %(Screen.cols)x%(Screen.rows) characters, theme %(Sys.theme)"])
    lines.add(["NETWORK", Sys.network])
    var bat = Sys.battery
    if (bat != null) lines.add(["BATTERY", "%(bat.percent)\%, " + (bat.charging ? "charging" : (bat.onMains ? "on mains" : "on battery"))])
    lines.add(["FIRMWARE", Text.cut(Sys.firmware, 60)])
    var y = v.y + 3
    for (l in lines) {
      if (l != null) Screen.text(v.x + 2, y, Color.sub, Text.left(l[0], 11) + Color.ink(Color.text) + l[1])
      y = y + 1
    }
    if (y + 1 < v.bottom) Screen.text(v.x + 2, y + 1, Color.sub, "Enter or Tab opens SETTINGS: mouse, themes, power and the rest")
  }

  settings(v) {
    var answer = Setting.answer
    if (answer != null) _note = answer
    if (_keep != null) _note = [Color.hi, "Keep %(_keep[0])x%(_keep[1])? Press Y or Enter. It goes back in %(((_keep[2] - Sys.ticks) / 1000).ceil.max(0))"]
    var list = items
    var n = list.count
    var narrow = v.w < 84
    var x = v.x + 2
    var y = v.y + 3
    var ox = x + (narrow ? 21 : 24)
    var vx = ox + (narrow ? 20 : 28)
    var end = v.right - 2
    var room = (v.bottom - 6 - y).max(1)
    _row = _row.min(n - 1).max(0)
    _top = _top.min(_row).max(_row - room + 1)
    _groupsAt = Rect.new(x, y, ox - x - 1, 10)
    _itemsAt = Rect.new(ox, y, end - ox, (n - _top).min(room))
    _less = vx
    _more = null
    for (i in 0..9) {
      var on = i == _group
      if (y + i >= v.bottom) break
      Screen.fill(x, y + i, ox - x - 2, 1, " ", Color.text, on ? Color.text : Color.back)
      Screen.text(x + 1, y + i, on ? Color.back : Color.text, on ? Color.text : Color.back, Settings.groups[i])
    }
    for (i in 0...room.max(10)) {
      if (y + i < v.bottom) Screen.put(ox - 1, y + i, "│", Color.line, Color.back)
    }
    for (i in _top...n.min(_top + room)) {
      var s = list[i]
      var on = i == _row
      var bg = on ? Color.input : Color.back
      var yy = y + i - _top
      var value = s.value
      var ok = value[0]
      var t = ok ? s.say(value[1]) : value[1]
      var wanted = s.id == "resolution" && _want != null
      if (wanted) t = "%(_want[0])x%(_want[1])"
      Screen.fill(ox, yy, end - ox, 1, " ", Color.text, bg)
      Screen.text(ox + 1, yy, on ? Color.hi : Color.text, bg, Text.cut(s.name, vx - ox - 2))
      var e = Screen.text(vx + 2, yy, !ok ? Color.sub : (on ? Color.hi : Color.gw), bg, Text.cut(t, end - vx - 4))
      if (ok && s.isNumber && end - vx > 32) {
        var at = vx + (s.words.to > 99 ? 6 : 5)
        Bar.draw(at, yy, Num.fromString(value[1]), s.words.to, on ? Color.hi : Color.gw, bg)
        e = at + 20
      }
      if (wanted) e = Screen.text(e, yy, Color.sub, bg, "  Enter uses it")
      if (on && ok && s.isChoice) {
        Screen.put(vx, yy, "◄", Color.hi, bg)
        Screen.put(e + 1, yy, "►", Color.hi, bg)
        _more = e + 1
      }
    }
    if (n == 0) Screen.text(ox + 1, y, Color.sub, "There are no programs in /home/programs")
    var hy = v.bottom - 5
    if (hy > y + 9) {
      if (item != null) {
        var l = Text.wrap(item.help, end - x)
        for (i in 0...l.count.min(2)) Screen.text(x, hy + i, Color.sub, l[i])
      }
      Screen.text(x, hy + 2, _note[0], Text.cut(_note[1], end - x))
    } else {
      Screen.text(ox + 1, v.bottom - 2, _note[0], Text.cut(_note[1], end - ox - 1))
    }
    if (_group == 1) {
      var py = y + n.max(10) + 1
      if (v.bottom - 6 - py < 5) py = y + n + 1
      var ph = (v.bottom - 6 - py).min(12)
      if (ph >= 5) _picture.draw(Rect.new(ox + 1, py, (end - ox - 2).min(80), ph), Color.back)
    }
    if (_group == 0 && y + n + 7 < v.bottom - 6) {
      var names = ["Back", "Node", "Text", "Sub", "Line", "Inet", "Gw", "Pc", "Ok", "Unk", "Bad", "Hi", "Input"]
      var cx = ox + 1
      var cy = y + n + 2
      for (k in 0...names.count) {
        if (cx + 14 > end) {
          cx = ox + 1
          cy = cy + 1
        }
        if (cy >= v.bottom - 6) break
        Screen.fill(cx, cy, 2, 1, "█", k, Color.back)
        Screen.text(cx + 3, cy, Color.sub, names[k])
        cx = cx + 11
      }
    }
    Screen.text(x, v.bottom - 1, Color.sub, narrow ? "↑↓ choose  ←→ change  Tab next group" : "↑↓ choose   ←→ change   Tab the next group   Esc overview")
  }

  // ---- changing ----
  change(d) {
    var s = item
    if (s == null) return
    var value = s.value
    if (!value[0]) {
      _note = [Color.gw, value[1]]
      return
    }
    _note = [Color.text, ""]
    if (s.id == "resolution") {
      var modes = Screens.modes
      var now = _want == null ? [Screen.width, Screen.height] : _want
      var i = 0
      for (k in 0...modes.count) {
        if (modes[k][0] == now[0] && modes[k][1] == now[1]) i = k
      }
      if (modes.count > 0) _want = modes[(i + d) % modes.count]
      return
    }
    if (["wifi", "bluetooth", "cores", "keyboard", "browser"].contains(s.id)) _note = [Color.sub, "One moment ..."]
    s.change(d, true)
    if (_group == 9) Settings.forget()
  }
  enter() {
    var s = item
    if (s == null) return
    if (s.id == "resolution") return tryResolution()
    if (s.isNumber) return
    if (s.isChoice) return change(1)
    var value = s.value
    if (!value[0]) {
      _note = [Color.gw, value[1]]
    } else if (s.command.startsWith("!")) {
      Later.show(s.command[1..-1])
    } else {
      Setting.change(s.id == "password" && value[1] == "make one" ? "user new" : s.command)
    }
  }
  // back again after 10 seconds, if nobody can see it
  tryResolution() {
    var w = Screen.width
    var h = Screen.height
    var want = _want
    _want = null
    if (want == null || (want[0] == w && want[1] == h)) {
      _note = [Color.sub, Screens.modes.count < 2 ? "It cannot be changed while the monitor is on" : "Choose another one with the arrows first"]
    } else if (!Screens.resolution(want[0], want[1])) {
      _note = [Color.bad, "This screen or its firmware does not offer %(want[0])x%(want[1])"]
    } else {
      _keep = [want[0], want[1], Sys.ticks + 10000, w, h]
      tick()
    }
  }
  tick() {
    if (_keep == null) return
    if (Sys.ticks >= _keep[2]) {
      back()
    } else {
      Timer.after(500) { tick() }
    }
    Screen.later()
  }
  back() {
    var k = _keep
    _keep = null
    Screens.resolution(k[3], k[4])
    _note = [Color.text, "Went back to %(k[3])x%(k[4])"]
  }

  // ---- keys and clicks ----
  click() {
    if (Window.hit(_overAt)) {
      _settings = false
    } else if (Window.hit(_setAt)) {
      show(-1)
    } else if (!_settings) {
      return false
    } else if (Window.hit(_groupsAt)) {
      go(Sys.mouseY - _groupsAt.y)
    } else if (Window.hit(_itemsAt)) {
      var n = _top + Sys.mouseY - _itemsAt.y
      var x = Sys.mouseX
      if (n != _row) {
        _row = n
        clear()
      } else if ((x - _less).abs <= 1) {
        change(-1)
      } else if (_more != null && (x - _more).abs <= 1) {
        change(1)
      } else if (x > _less) {
        enter()
      }
    } else {
      return false
    }
    return true
  }
  key(k) {
    if (_keep != null && !k.isMouse) {
      if (Text.lower(k.char) == "y" || k.name == "enter") {
        Screens.keepResolution()
        Sys.log("settings: resolution %(_keep[0])x%(_keep[1])")
        _note = [Color.ok, "Saved: %(_keep[0])x%(_keep[1])"]
        _keep = null
        return true
      }
      if (Text.lower(k.char) == "n" || k.name == "escape") {
        back()
        return true
      }
    }
    if (k.name == "click" || k.name == "doubleclick") return click()
    if (k.name == "drag" || k.name == "drop") return _settings && _group == 1 && _picture.key(k)
    var c = Text.lower(k.char)
    if (!_settings) {
      if (k.name != "enter" && k.name != "tab" && c != "s") return false
      show(-1)
      return true
    }
    var n = items.count
    if (k.name == "up") {
      clear()
      if (_row > 0) {
        _row = _row - 1
      } else {
        go(_group - 1)
        _row = (items.count - 1).max(0)
      }
    } else if (k.name == "down") {
      clear()
      if (_row < n - 1) _row = _row + 1 else go(_group + 1)
    } else if (k.name == "wheelup" || k.name == "wheeldown") {
      clear()
      _row = (_row + (k.name == "wheelup" ? -1 : 1)).min(n - 1).max(0)
    } else if (k.name == "left" || c == "-") {
      change(-1)
    } else if (k.name == "right" || c == "+") {
      change(1)
    } else if (k.name == "tab") {
      go(_group + (k.shift ? -1 : 1))
    } else if (k.name == "enter" || c == " ") {
      enter()
    } else if (k.name == "escape") {
      _settings = false
    } else if (c == "e") {
      Sys.edit("/src/config/themes.wren")
    } else {
      return false
    }
    return true
  }
}

// Start+A: what is changed most often, in one small window under the top bar. The rows are those of SETTINGS.
class Quick is Window {
  construct new() { super() }
  open(text) {
    _sel = 0
    Sys.log("menu: quick settings")
  }
  draw(view) {
    var node = Color.node
    var w = (Screen.cols - 2).min(50)
    _rows = ["sound", "volume", "output", "brightness", "turn", "wifi", "bluetooth", "theme", "wallpaper", "size", "power", "fan", "toasts", "firewall"].where {|id| Setting.has(id) }.map {|id| Settings.find(id) }.take(Screen.rows - 8).toList
    var n = _rows.count
    if (_sel >= n + 4) _sel = 0
    var r = frame(Screen.cols - w - 1, 1, w, n + 6, "QUICK SETTINGS")
    for (i in 0...n) {
      var s = _rows[i]
      var value = Setting.get(s.id)
      var on = i == _sel
      var bg = on ? Color.input : node
      var y = r.y + 2 + i
      var x = r.x + 19
      Screen.fill(r.x + 1, y, w - 2, 1, " ", Color.text, bg)
      Screen.text(r.x + 2, y, on ? Color.hi : Color.text, bg, Text.cut(s.name, 16))
      if (s.isSwitch) {
        Screen.text(x + 2, y, value == "on" ? Color.back : Color.sub, value == "on" ? Color.ok : Color.line, value == "on" ? "  ON  " : "  OFF ")
        continue
      }
      Screen.put(x, y, "◄", Color.hi, bg)
      Screen.put(r.right - 3, y, "►", Color.hi, bg)
      if (s.isNumber) {
        Bar.draw(x + 2, y, Num.fromString(value), s.words.to, Color.gw, bg)
        Screen.text(x + 23, y, on ? Color.hi : Color.text, bg, value)
      } else {
        var t = s.say(value)
        if (s.id == "output") t = t.replace("auto: ", "")
        if (s.id != "wallpaper") t = t.split(":")[0]
        Screen.text(x + 2, y, on ? Color.hi : Color.gw, bg, Text.cut(t, r.right - 5 - x))
      }
    }
    _foot = []
    var at = [2, 14, 26, 34]
    var names = ["SETTINGS", "CALENDAR", "LOCK", "POWER"]
    for (i in 0..3) {
      var on = _sel == n + i
      var b = Rect.new(r.x + at[i], r.bottom - 2, names[i].count + 2, 1)
      Screen.text(b.x, b.y, on ? Color.back : Color.hi, on ? Color.text : Color.line, " %(names[i]) ")
      _foot.add(b)
    }
  }
  press(i) {
    if (i == 0) {
      Windows.close()
      TheSystem.show(-1)
    } else if (i == 1) {
      Windows.open("calendar")
    } else if (i == 3) {
      Windows.open("power")
    } else {
      Windows.close()
      if (Setting.has("lock-now")) Later.run("lock") else Sys.status(Color.gw, "No password yet: SETTINGS, User and lock, makes one")
    }
  }
  key(k) {
    if (k.ctrl) return false
    var n = _rows.count
    if (k.name == "click" || k.name == "doubleclick") {
      if (!hit) return false
      for (i in 0..3) {
        if (Window.hit(_foot[i])) {
          press(i)
          return true
        }
      }
      var i = Sys.mouseY - rect.y - 2
      if (i < 0 || i >= n) return true
      _sel = i
      var x = Sys.mouseX - rect.x - 21
      var s = _rows[i]
      if (x < -3) return true
      if (s.isNumber && x >= 0 && x < 20) {           // straight to there
        var to = (((x + 1) * s.words.to / 20 / 5).round * 5).max(s.words.from).min(s.words.to)
        Setting.change(s.line("%(to)"), "%(s.name): %(to)")
      } else {
        s.change(x < 0 && !s.isSwitch ? -1 : 1, false)
      }
      return true
    }
    if (k.name == "up" || k.name == "wheelup" || (k.name == "tab" && k.shift)) {
      _sel = (_sel - 1) % (n + 4)
    } else if (k.name == "down" || k.name == "wheeldown" || k.name == "tab") {
      _sel = (_sel + 1) % (n + 4)
    } else if (k.name == "left" || k.name == "right") {
      var d = k.name == "left" ? -1 : 1
      if (_sel >= n) _sel = n + (_sel - n + d) % 4 else _rows[_sel].change(d, false)
    } else if (k.name == "enter" || k.char == " ") {
      if (_sel >= n) press(_sel - n) else _rows[_sel].change(1, false)
    } else {
      return false
    }
    return true
  }
}

// Start+Shift+M, or "monitor window": the picture of the screens, what they show, and which is the main one.
class ScreensWindow is Window {
  construct new() {
    super()
    _picture = Picture.new()
    _until = null                                     // a choice that goes back by itself when nobody says that it is good
    _undo = null                                      // how to go back
    _items = []
    _pick = List.filled(5, null)                      // [width, height, rate] that is chosen for a screen, but not used yet
    _looks = false
  }
  open(text) {
    _sel = 0
    _note = ""
    _pick = List.filled(5, null)
    Sys.log("menu: the screens")
    if (!_looks) look()
  }
  // the rate of a screen is counted while the window is open
  look() {
    _looks = Windows.current == "screens" || Windows.current == ""
    if (!_looks) return
    Timer.after(1000) { look() }
    if (Windows.current == "screens" && _until == null) Screen.later()
  }
  name(i) {
    var all = Screens.all
    if (!Screens.desktop && (i == 0 || all.count == 2)) return i == 0 ? "LAPTOP" : "MONITOR"
    if (i >= all.count) return ""
    return all.where {|s| s[0] == all[i][0] }.count > 1 || all.count > 2 ? "%(i + 1) " + Text.cut(all[i][0], 10) : Text.cut(all[i][0], 12)
  }
  static hertz(r) { r % 10 == 0 || r >= 1000 ? "%((r / 10).round) Hz" : "%((r / 10).floor).%(r % 10) Hz" }
  // what is counted is a little off: the rate that the monitor lists is meant
  rate(i, now) {
    var best = now[2]
    for (r in Screens.rates(i, now[0], now[1])) {
      if (now[2] > 0 && (r - now[2]).abs < 15) best = r
    }
    return best
  }
  // one line for a screen: its name, its size, its rate
  line(i, row, x, y, w) {
    var now = Screens.now(i)
    if (now == null) return
    var node = Color.node
    var p = _pick[i]
    Screen.text(x, y, Color.sub, node, Text.cut(name(i), 12))
    var e = x + 14
    if (now[3] == 0) {
      Screen.text(e, y, Color.text, node, "%(now[0])x%(now[1])")
      e = e + 13
    } else {
      e = button("size %(i)", row, e, y, "◄ %(p == null ? now[0] : p[0])x%(p == null ? now[1] : p[1]) ►", p != null)
    }
    if (now[3] == 2) {
      e = button("rate %(i)", row, e, y, "◄ %(ScreensWindow.hertz(p == null ? now[2] : p[2])) ►", p != null)
    } else if (p == null) {
      var t = now[2] == 0 ? "" : ScreensWindow.hertz(rate(i, now))
      if (now[6] > now[2] + 15) t = t + (t == "" ? "can do " : ", can do ") + ScreensWindow.hertz(now[6])
      Screen.text(e, y, Color.sub, node, Text.cut(t, x + w - 6 - e))
    }
    if (Screens.fit(i) >= 0) {
      var f = p == null ? Screens.fit(i) : p[3]
      if ((p == null ? now[0] : p[0]) != now[4] || (p == null ? now[1] : p[1]) != now[5]) e = button("fit %(i)", row, e, y, "◄ %(["BARS", "FILL", "1:1"][f]) ►", p != null)
    }
    if (p != null) button("use %(i)", row, e, y, "USE IT", false)
  }
  // the next size or rate, d: 1 or -1
  turnOver(what, d) {
    var i = Num.fromString(what[-1])
    var now = Screens.now(i)
    var p = _pick[i] == null ? [now[0], now[1], now[3] == 2 ? now[2] : 0, Screens.fit(i)] : _pick[i]
    _note = ""
    if (what.startsWith("fit")) {
      _pick[i] = [p[0], p[1], p[2], (p[3] + d) % 3]
    } else if (what.startsWith("size")) {
      var all = Screens.sizes(i)
      if (all.count < 2) {
        _note = "This screen has no other size here"
        return
      }
      var at = -1
      for (k in 0...all.count) {
        if (all[k][0] == p[0] && all[k][1] == p[1]) at = k
      }
      var n = all[(at + d) % all.count]
      var rates = now[3] == 2 ? Screens.rates(i, n[0], n[1]) : []
      _pick[i] = [n[0], n[1], rates.count > 0 ? rates[0] : 0, p[3]]
    } else {
      var rates = Screens.rates(i, p[0], p[1])
      if (rates.count < 2) {
        _note = "It has only this rate at %(p[0])x%(p[1])"
        return
      }
      var at = 0
      for (k in 0...rates.count) {
        if ((rates[k] - p[2]).abs < 5) at = k
      }
      _pick[i] = [p[0], p[1], rates[(at + d) % rates.count], p[3]]
    }
    if (_pick[i][0] == now[0] && _pick[i][1] == now[1] && (now[3] < 2 || (_pick[i][2] - now[2]).abs < 5) && _pick[i][3] == Screens.fit(i)) _pick[i] = null
  }
  // something else is on the screens now; it goes back by itself unless somebody says that it is good
  ask(undo) {
    _undo = undo
    _until = Sys.ticks + (Screens.fit(0) >= 0 ? 15000 : 12000)
    _sel = 1
    Windows.open("screens", "again")
    tick()
  }
  add(what, row, r) { _items.add([what, row, r]) }
  button(what, row, x, y, label, lit) {
    var on = _items.count == _sel
    Screen.text(x, y, on || lit ? Color.back : Color.hi, on ? Color.text : (lit ? Color.ok : Color.line), " %(label) ")
    add(what, row, Rect.new(x, y, label.count + 2, 1))
    return x + label.count + 3
  }
  draw(view) {
    var node = Color.node
    var w = (Screen.cols - 2).min(Screens.fit(0) >= 0 ? 74 : 66)
    var count = Screens.all.count
    var two = count > 1
    var more = (count - 2).max(0)
    var high = (11 + more * 3).min(Screen.rows - 18 - more).max(5)
    var r = frame((Screen.cols - w) / 2, (Screen.rows - high - 16 - more) / 2, w, high + more + (two ? 15 : 10), "SCREENS")
    var x = r.x + 3
    var y = r.y + 2
    _items = []
    add("picture", 0, Rect.new(r.x + 2, y, w - 4, high))
    if (_sel == 0 && two && _until == null) {
      Screen.put(r.x + 1, y + (high / 2).floor, "►", Color.hi, node)
      Screen.put(r.right - 2, y + (high / 2).floor, "◄", Color.hi, node)
    }
    _picture.draw(_items[0][2], node)
    y = y + high + 1
    if (_until != null) {
      if (_sel < 1 || _sel > 2) _sel = 1
      Screen.text(x, y, Color.hi, node, "Is it good like this? It goes back by itself in %(((_until - Sys.ticks) / 1000).floor.max(0))")
      button("back", 1, button("keep", 1, x, y + 2, "KEEP IT", false), y + 2, "GO BACK", false)
      return
    }
    if (two) {
      var now = Screens.shows
      Screen.text(x, y, Color.sub, node, "Show")
      var e = x + 7
      for (b in [["beside", "BESIDE EACH OTHER"], ["both", "THE SAME"], ["laptop", name(0)], ["only", count > 2 ? "MONITORS" : name(1)]]) e = button(b[0], 1, e, y, b[1], now == b[0])
      y = y + 2
      Screen.text(x, y, Color.sub, node, "Main")
      e = x + 7
      for (i in 0...count.min(4)) e = button("main %(i)", 2, e, y, name(i), Screens.split && Screens.first == i)
      if (Screens.split && e < r.right - 17) button("swap", 2, e + (count > 2 ? 0 : 2), y, "CHANGE OVER", false)
      y = y + 2
    }
    for (i in 0...count) line(i, 3 + i, x, y + i, w)
    y = y + count + 1
    var e = x
    // which of them hang, or stand, upside down
    Screen.text(x, y, Color.sub, node, "Turned")
    e = x + 7
    for (i in 0...count.min(4)) e = button("turn %(i)", 9, e, y, name(i), Screens.turned(i))
    if (!two) button("find", 9, e, y, "LOOK FOR A MONITOR", false)
    if (_sel >= _items.count) _sel = 0
    var help = two ? (count > 2 ? "Move them with the pointer or a finger; or its number, then arrows" : "Move a screen: pointer, finger or the arrow keys") : "There is one screen. Plug a monitor in, then look for it"
    if (_items[_sel][0].startsWith("size") || _items[_sel][0].startsWith("rate")) {
      var n = Screens.now(Num.fromString(_items[_sel][0][-1]))
      help = "←→ another one, then USE IT. Made for %(n[4])x%(n[5])"
    }
    if (_items[_sel][0].startsWith("turn")) help = "Upside down, and back: for a screen that hangs that way"
    if (_items[_sel][0].startsWith("fit")) help = "←→ BARS: its shape is kept, FILL: the whole screen, 1:1: its real size"
    Screen.text(x, y + 2, _note != "" ? Color.gw : Color.sub, node, Text.cut(_note != "" ? _note : help, w - 6))
    Screen.text(x, y + 3, Color.sub, node, Text.cut(two && Screens.split ? "Start+Tab: the other screen   Start+O: changes them over" : "Tab: next   Enter: use it   Esc: close", w - 6))
  }

  back() {
    _until = null
    _undo.call()
    _pick = List.filled(5, null)
    _note = "It is as it was before"
    _sel = 0
    Sys.log("screens: back")
    Screen.later()
  }
  tick() {
    if (_until == null) return
    if (Sys.ticks < _until) {
      Timer.after(250) { tick() }
      if (Windows.current == "screens") Screen.later()
      return
    }
    back()
    Sys.status(Color.gw, "The screens are as they were before: nobody pressed Keep")
  }
  go(what) {
    _note = ""
    if (what.startsWith("main ")) {
      Screens.main(Num.fromString(what[-1]))
      if (!Screens.split) _note = "It counts when they are beside each other"
      Sys.log("screens: %(what)")
    } else if (what.startsWith("turn ")) {
      Screens.turn(Num.fromString(what[-1]))
    } else if (what == "swap") {
      Screens.swap()
    } else if (what == "find") {
      Windows.close()
      Later.show("monitor find")
    } else if (what == "keep") {
      _until = null
      Screens.save()
      Screens.keepResolution()
      _note = "Kept, also for the next start"
      Sys.status(Color.text, "Ready")
      _sel = 0
      Sys.log("screens: kept")
    } else if (what == "back") {
      back()
    } else if (what.startsWith("size") || what.startsWith("rate") || what.startsWith("fit")) {
      turnOver(what, 1)
    } else if (what.startsWith("use")) {
      var i = Num.fromString(what[-1])
      var p = _pick[i]
      var now = Screens.now(i)
      _pick = List.filled(5, null)
      Sys.log("screens: %(i) to %(p[0])x%(p[1]), %(p[2])")
      var fit = Screens.fit(i)
      if (!Screens.use(i, p[0], p[1], p[2], p[3])) {
        _note = "This screen does not take %(p[0])x%(p[1])"
        return
      }
      ask(Fn.new { Screens.use(i, now[0], now[1], now[2], fit) })
    } else if (what != "picture" && what != Screens.shows) {
      var was = [Screens.shows, Screens.first]
      Sys.log("screens: shows " + ({ "both": "the same", "only": "monitor" }[what] || what))
      if (!Screens.show(what)) {
        _note = "That screen does not take a picture"
        return
      }
      _pick = List.filled(5, null)
      ask(Fn.new {
        Screens.main(was[1])
        Screens.show(was[0])
      })
    }
  }
  click() {
    if (!hit) return _until != null
    var at = null
    for (i in 0..._items.count) {
      if (Window.hit(_items[i][2])) at = i
    }
    if (at == null && Sys.touch) {
      for (i in 1..._items.count) {
        if (Window.near(_items[i][2])) at = i
      }
    }
    if (at == 0 && _until == null) {
      var i = _picture.under(Sys.mouseX, Sys.mouseY)
      if (i != null) _picture.pick = i
    }
    if (at != null && !(_until != null && at == 0)) {
      _sel = at
      go(_items[at][0])
    }
    return true
  }
  key(k) {
    if (k.name == "drag" || k.name == "drop") {
      _picture.key(k)
      return true
    }
    if (k.name == "click") return click()
    if (k.name == "doubleclick") return hit || _until != null
    if (k.name == "escape" || (k.ctrl && k.char == "c")) {
      if (_until == null) return false
      back()
      return true
    }
    if (_until != null && (k.char == "y" || k.char == "n")) {
      go(k.char == "y" ? "keep" : "back")
      return true
    }
    var n = _items.count
    var digit = k.char == null || k.char == "" ? null : Num.fromString(k.char)
    if (digit != null && digit > 0 && digit <= Screens.all.count && _until == null) {
      _picture.pick = digit - 1
      _sel = 0
      return true
    }
    var arrow = { "up": "above", "down": "below", "left": "left", "right": "right" }[k.name]
    if (k.name == "tab") {
      _sel = (_sel + (k.shift ? -1 : 1)) % n
      if (_until != null && _sel == 0) _sel = k.shift ? n - 1 : 1
      _note = ""
    } else if (k.name == "enter" || k.char == " ") {
      if (_sel == 0) _sel = n > 1 ? 1 : 0 else go(_items[_sel][0])
    } else if (arrow == null) {
      return false
    } else if (_sel == 0) {
      if (Screens.at(1) != null) _picture.push(arrow) else if (k.name == "down") _sel = 1
    } else if ((k.name == "left" || k.name == "right") && (_items[_sel][0].startsWith("size") || _items[_sel][0].startsWith("rate") || _items[_sel][0].startsWith("fit"))) {
      turnOver(_items[_sel][0], k.name == "left" ? -1 : 1)
    } else if (k.name == "left" || k.name == "right") {
      var i = _sel + (k.name == "left" ? -1 : 1)
      if (i > 0 && i < n) _sel = i
    } else {
      var d = k.name == "up" ? -1 : 1
      var row = _items[_sel][1] + d
      while (row >= 0 && row < 10) {
        for (i in 0...n) {
          if (_items[i][1] != row) continue
          if (!(_until != null && i == 0)) _sel = i
          return true
        }
        row = row + d
      }
    }
    return true
  }
}

var TheSystem = SystemTab.new()
Tabs.system(TheSystem)
Windows.add("quick", Quick.new(), 500)
Windows.add("screens", ScreensWindow.new())
Commands.add("settings", "mouse, themes, power and everything else that can be changed while it runs: settings [mouse | power | ...]") {|args|
  if (args.count == 0) return TheSystem.show(-1)
  var w = args[0]
  if (w == "overview") return TheSystem.show(null)
  for (i in 0..9) {
    if (Settings.words[i].startsWith(Text.lower(w))) {
      TheSystem.show(i)
      if (args.count > 1) TheSystem.point(Text.lower(args[1..-1].join(" ")))
      return
    }
  }
  Term.print("usage: settings [" + Settings.words.join(" | ") + "]")
}
