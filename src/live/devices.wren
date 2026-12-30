// The window DEVICES ("devices window", SETTINGS under Sound, or typed into the search): everything in and on this PC, sorted by what it is for, and a switch
// where that is safe. What a switch does, and what has to be asked first, is in src/kernel/devices.c; the command devices does the same in the terminal.
import "silden" for Screen, Sys, Color, Text, Rect, Devices, Setting, Windows, Window

class DevicesWindow is Window {
  construct new() {
    super()
    _hits = []
  }
  open(text) {
    _sel = 0
    _top = 0
    _ask = null                                       // the device that is to be switched off, when something has to be said first
    _yes = false
    Sys.log("menu: devices")
  }
  // the lines: a word is a heading, a number is a device
  lines(all) {
    var o = []
    var kind = null
    for (i in 0...all.count) {
      if (all[i][0] != kind) {
        if (kind != null) o.add("")
        kind = all[i][0]
        o.add(kind)
      }
      o.add(i)
    }
    return o
  }
  draw(view) {
    _all = Devices.all
    var n = _all.count
    var node = Color.node
    var lines = lines(_all)
    var w = (Screen.cols - 2).min(92)
    var h = (lines.count + 7).min(Screen.rows - 3)
    var r = frame(((Screen.cols - w) / 2).floor, 1, w, h, "DEVICES")
    _sel = _sel.min(n - 1).max(0)
    _hits = []
    var room = h - 7
    var at = lines.indexOf(_sel)
    if (at < _top + 2) _top = (at - 2).max(0)
    if (at >= _top + room) _top = at - room + 1
    _top = _top.min((lines.count - room).max(0))
    var x = r.x + 2
    var wide = ((w - 20) * 0.42).floor
    for (k in 0...room.min(lines.count - _top)) {
      var l = lines[_top + k]
      var y = r.y + 2 + k
      if (l is String) {
        Screen.text(x, y, Color.sub, node, l)
        continue
      }
      var d = _all[l]
      var on = l == _sel
      var bg = on ? Color.input : node
      Screen.fill(r.x + 1, y, w - 2, 1, " ", Color.text, bg)
      Screen.put(x, y, d[5] == 2 ? "►" : (d[4] == 2 ? "○" : "●"), d[5] == 2 ? Color.hi : (d[4] == 1 ? Color.ok : Color.line), bg)
      Screen.text(x + 2, y, on ? Color.hi : Color.text, bg, Text.cut(d[2], wide))
      Screen.text(x + 4 + wide, y, d[5] == 2 ? Color.ok : Color.sub, bg, Text.cut(d[3], w - wide - 18))
      if (d[4] > 0) Screen.text(r.right - 9, y, d[4] == 1 ? Color.back : Color.sub, d[4] == 1 ? Color.ok : Color.line, d[4] == 1 ? "  ON  " : "  OFF ")
      _hits.add([Rect.new(r.x + 1, y, w - 2, 1), l, r.right - 10])
    }
    if (_top > 0) Screen.put(r.right - 2, r.y + 2, "▲", Color.hi, node)
    if (_top + room < lines.count) Screen.put(r.right - 2, r.y + 1 + room, "▼", Color.hi, node)
    var y = r.bottom - 4
    if (_ask != null) {
      var say = Text.wrap(_ask[6] + ".", w - 4)
      for (i in 0...say.count.min(2)) Screen.text(x, y + i, Color.gw, node, say[i])
      _no = Rect.new(x, r.bottom - 2, 15, 1)
      _go = Rect.new(x + 17, r.bottom - 2, 24, 1)
      Window.button(_no.x, _no.y, "LEAVE IT ON", !_yes)
      Window.button(_go.x, _go.y, "SWITCH IT OFF ANYWAY", _yes)
      return
    }
    var d = n > 0 ? _all[_sel] : null
    if (d == null) return
    Screen.text(x, y, Color.text, node, Text.cut(d[2] + (d[3] == "" ? "" : ": " + d[3]), w - 4))
    var keys = []
    if (d[5] == 1) keys.add(["Enter", "the sound goes here"])
    if (d[4] > 0) keys.add([d[5] > 0 ? "Space" : "Enter", d[4] == 1 ? "switch off" : "switch on"])
    if (d[0] == "SOUND OUT") keys.add(["A", "let sildenOS choose"])
    keys.add(["Esc", "close"])
    Screen.text(x, r.bottom - 2, Color.sub, node, keys.map {|p| Color.ink(Color.hi) + p[0] + Color.ink(Color.sub) + " " + p[1] }.join("   "))
  }
  // the switch. sure: it was asked already
  flip(d, sure) {
    _ask = null
    if (d[4] == 0) return
    var on = d[4] == 2
    if (!on && d[6] != "" && !sure) {
      _ask = d
      _yes = false
      return
    }
    Setting.change("devices %(on ? "on" : "off") %(d[1])" + (sure ? " sure" : ""), "%(d[2]) is switched %(on ? "on" : "off")")
  }
  enter(d) {
    if (d[5] == 1) Setting.change("devices use %(d[1])", "The sound goes to: %(d[2])") else if (d[5] == 0) flip(d, false)
  }
  key(k) {
    var n = _all == null ? 0 : _all.count
    if (n == 0) return false
    if (_ask != null) {
      if (k.name == "click") {
        if (Window.hit(_go)) flip(_ask, true) else if (Window.hit(_no)) _ask = null
        return true
      }
      if (["left", "right", "tab", "up", "down"].contains(k.name)) {
        _yes = !_yes
      } else if (k.char == "y" || (k.name == "enter" && _yes)) {
        flip(_ask, true)
      } else if (k.name != "doubleclick") {
        _ask = null
      }
      return true
    }
    if (k.ctrl) return false
    if (k.name == "click" || k.name == "doubleclick") {
      if (!hit) return false
      for (z in _hits) {
        if (!Window.hit(z[0])) continue
        var again = k.name == "doubleclick" || (Sys.touch && _sel == z[1])
        _sel = z[1]
        if (Sys.mouseX >= z[2]) {
          if (k.name == "click") flip(_all[_sel], false)
        } else if (again) {
          if (_all[_sel][5] == 1) enter(_all[_sel])
        }
      }
      return true
    }
    if (k.name == "up" || k.name == "wheelup" || (k.name == "tab" && k.shift)) {
      _sel = (_sel - 1) % n
    } else if (k.name == "down" || k.name == "wheeldown" || k.name == "tab") {
      _sel = (_sel + 1) % n
    } else if (k.name == "home") {
      _sel = 0
    } else if (k.name == "end") {
      _sel = n - 1
    } else if (k.name == "enter") {
      enter(_all[_sel])
    } else if (k.char == " ") {
      flip(_all[_sel], false)
    } else if (k.char == "a") {
      Setting.change("sound output auto", "sildenOS chooses where the sound goes")
    } else {
      return false
    }
    return true
  }
}

Windows.add("devices", DevicesWindow.new(), 700)
