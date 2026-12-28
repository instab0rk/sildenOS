// The Bluetooth window (Start+K, or its sign in the top bar): on and off, what is paired, looking for keyboards, mice and headphones, and pairing them.
// The kernel does the work in the background (src/kernel/bluetooth.c); here it is only shown and asked for. So the window can be closed meanwhile, and a
// notification says how it ended.
import "silden" for Screen, Sys, Color, Text, Rect, Bluetooth, Windows, Window

class BluetoothWindow is Window {
  construct new() {
    super()
    _items = []
  }
  open(text) {
    _items = [["switch", 0], ["device", 0]]           // drawing makes the real ones, and keeps what was chosen
    _at = Windows.column("bluetooth")
    _before = null
    _sel = Bluetooth.paired.count > 0 ? 1 : -1        // -1: LOOK, as soon as it is drawn
    _sure = null
    _note = ""
    Sys.log("menu: Bluetooth")
  }
  add(what, n, r) {                                   // something that can be chosen. true: it is
    _items.add([what, n, r])
    return _items.count - 1 == _sel
  }
  button(what, x, y, label) { Window.button(x, y, label, add(what, 0, Rect.new(x, y, label.count + 4, 1))) }
  static kind(k) { k == 1 ? "keyboard" : (k == 2 ? "mouse" : (k == 3 ? "keyboard, mouse" : (k == 4 ? "headphones" : "device"))) }

  pairing(s, dots) {                                  // nothing else counts now
    var r = frame(_x, 1, _w, 13, "BLUETOOTH")
    var node = Color.node
    var x = r.x + 2
    var y = r.y + 2
    _before = "pairs"
    if (_sel < 0 || _sel > 1) _sel = 0
    Screen.text(x, y, Color.text, node, "Pairing with " + Color.ink(Color.hi) + Text.cut(s.name, _w - 17))
    var quiet = !s.asked && s.number == 0
    Screen.text(x, y + 2, quiet ? Color.sub : Color.text, node, s.asked ? "Does it show the same number?" : (s.number > 0 ? "Type this on the new keyboard, then Enter there:" : (s.talks ? "Asking what it can do " : "One moment ") + dots))
    if (!quiet) {
      var at = r.x + ((_w - 19) / 2).floor
      var digits = "%(1000000 + s.number)"[1..-1]
      Screen.fill(at, y + 4, 19, 3, " ", Color.back, Color.text)
      for (i in 0..5) Screen.put(at + 4 + i * 2, y + 5, digits[i], Color.back, Color.text)
    }
    if (s.asked) {
      button("yes", x, y + 8, "YES")
      button("no", x + 9, y + 8, "NO")
    } else {
      button("cancel", x, y + 8, "STOP")
      _sel = 0
    }
  }

  row(what, n, y) {                                   // a line of a list: its background
    var r = Rect.new(rect.x + 1, y, _w - 2, 1)
    var bg = add(what, n, r) ? Color.input : Color.node
    Screen.fill(r, Color.text, bg)
    return bg
  }
  draw(view) {
    var s = Bluetooth.state
    var dots = "..."[0...(Sys.ticks / 400).floor % 4]
    var chosen = _sel >= 0 && _sel < _items.count ? _items[_sel] : (_sel < 0 ? ["look", 0] : ["", 0])
    var most = ((Screen.rows - 16) / 2).floor.max(2)
    var paired = Bluetooth.paired.take(most).toList
    var near = Bluetooth.near.take(most).toList
    var np = paired.count
    var nn = near.count
    _items = []
    _gone = null
    _w = (Screen.cols - 2).min(58)
    _x = _at < 0 ? Screen.cols - _w - 1 : _at - 1
    if (s.job == "pairs") return pairing(s, dots)
    var r = frame(_x, 1, _w, 13 + np.max(1) + nn.max(1), "BLUETOOTH")
    var node = Color.node
    var x = r.x + 2
    var y = r.y + 2

    // the same one as before, though there may be more now
    _sel = chosen[0] == "switch" ? 0 : (chosen[0] == "device" ? 1 + chosen[1] : (chosen[0] == "near" ? 1 + np + chosen[1] : 1 + np + nn))
    if (_before != s.job) {
      if (_before == "looks" && nn > 0 && chosen[0] != "switch" && chosen[0] != "device") _sel = 1 + np + (chosen[0] == "near" ? chosen[1] : 0)
      if (_before == "pairs") _sel = s.result == 1 ? np : 1 + np + nn
      _before = s.job
    }
    _sel = _sel.min(1 + np + nn)

    var bg = row("switch", 0, y)
    var chip = s.chip.split(", ")
    var none = s.why.contains("no Bluetooth")
    var t = s.job == "starts" ? "Starting the chip, %(s.percent)\%" : (s.job == "stops" ? "One moment ..." : (s.up ? (chip.count > 1 ? chip[1..-1].join(", ") : (s.chip == "" ? "Ready" : s.chip)) :
      (!s.on ? "Switched off" : (none ? "no Bluetooth chip found: bluetooth report" : (s.why != "" ? s.why : "Rests until something is paired")))))
    Screen.text(x, y, _sel == 0 ? Color.hi : (!s.up && s.on && s.why != "" && s.job == "" ? Color.gw : Color.text), bg, Text.cut(t, _w - 13))
    Screen.text(r.right - 8, y, s.on ? Color.back : Color.sub, s.on ? Color.ok : Color.line, s.on ? "  ON  " : "  OFF ")

    y = y + 2
    Screen.text(x, y, Color.sub, node, "PAIRED")
    y = y + 1
    if (np == 0) {
      Screen.text(x + 2, y, Color.line, node, "Nothing yet")
      y = y + 1
    }
    for (i in 0...np) {
      var d = paired[i]
      bg = row("device", i, y)
      var on = _sel == 1 + i
      Screen.put(x, y, d[2] ? "●" : "○", d[2] ? Color.ok : Color.line, bg)
      Screen.text(x + 2, y, on ? Color.hi : Color.text, bg, Text.cut(d[0], 26))
      Screen.text(x + 29, y, d[2] ? Color.ok : Color.sub, bg, d[2] ? BluetoothWindow.kind(d[1]) : (d[1] == 4 ? "Enter connects" : "not there"))
      if (on) {
        _gone = Rect.new(r.right - 10, y, 8, 1)
        Screen.text(_gone.x, y, _sure == i ? Color.back : Color.hi, _sure == i ? Color.bad : Color.line, _sure == i ? " SURE?  " : " FORGET ")
      }
      y = y + 1
    }
    y = y + 1
    Screen.text(x, y, Color.sub, node, "NEARBY" + (s.job == "looks" ? "  looking around " + dots : ""))
    y = y + 1
    if (nn == 0) {
      Screen.text(x + 2, y, Color.line, node, s.job == "looks" ? "Nothing yet" : "Look for what is in pairing mode")
      y = y + 1
    }
    for (i in 0...nn) {
      var d = near[i]
      bg = row("near", i, y)
      var on = _sel == 1 + np + i
      Screen.text(x + 2, y, on ? Color.hi : Color.text, bg, Text.cut(d[0], 26))
      Screen.text(x + 29, y, Color.sub, bg, d[2] ? "paired already" : BluetoothWindow.kind(d[1]))
      if (on) Screen.text(r.right - 10, y, Color.hi, Color.line, "  PAIR  ")
      y = y + 1
    }
    y = y + 1
    if (s.job == "looks") button("cancel", x, y, "STOP") else button("look", x, y, "LOOK FOR DEVICES")
    var say = Text.wrap(_note != "" ? _note : (s.result > 0 ? s.said : "Hold its Bluetooth button until a light blinks"), _w - 4)
    for (i in 0...say.count.min(2)) Screen.text(x, y + 2 + i, _note != "" ? Color.text : [Color.sub, Color.ok, Color.bad, Color.sub][s.result], node, Text.cut(say[i], _w - 4))
  }

  go(i, forget) {
    if (i < 0 || i >= _items.count) return
    var what = _items[i][0]
    var n = _items[i][1]
    var ok = true
    _note = ""
    if (what == "device") {
      if (!forget) {
        var d = Bluetooth.paired[n]
        if (!d[2] && d[1] == 4) {
          ok = Bluetooth.do("join", n)
          if (ok) _note = "Connecting ... The headphones must be on"
        } else {
          _note = d[2] ? "It is connected. Del forgets it" : "It comes back when it is used: press a key, or move it"
        }
      } else if (_sure != n) {
        _sure = n
        return
      } else {
        ok = Bluetooth.do("forget", n)
        if (ok) _note = "Forgotten"
      }
    } else {
      ok = Bluetooth.do(what == "switch" ? (Bluetooth.state.on ? "off" : "on") : (what == "near" ? "pair" : what), n)
      if (["cancel", "yes", "no"].contains(what)) ok = true
    }
    _sure = null
    if (!ok) _note = "Something else is still going on: one moment"
  }
  leave(s) {                                          // false: the window may close
    if (s.job == "looks") Bluetooth.do("cancel")
    return false
  }
  click(s) {
    if (!hit) return s.job == "pairs" ? true : leave(s)
    if (_gone != null && Window.hit(_gone)) {
      go(_sel, true)
      return true
    }
    var at = null
    for (i in 0..._items.count) {
      if (at == null && Window.hit(_items[i][2])) at = i
    }
    if (at == null && Sys.touch) {
      for (i in 0..._items.count) {
        if (at == null && Window.near(_items[i][2])) at = i
      }
    }
    if (at != null) {
      if (_sel != at) _sure = null
      _sel = at
      _note = ""
      if (_items[at][0] != "device" || !Bluetooth.paired[_items[at][1]][2]) go(at, false)
    }
    return true
  }
  key(k) {
    var s = Bluetooth.state
    var n = _items.count
    if (k.name == "click") return click(s)
    if (k.name == "doubleclick") return hit           // its first click has done it
    if (k.name == "escape" || (k.ctrl && k.char == "c")) {
      if (s.job != "pairs") return leave(s)
      Bluetooth.do(s.asked ? "no" : "cancel")
      return true
    }
    if (k.ctrl) return false
    if (s.asked && (k.char == "y" || k.char == "n")) {
      Bluetooth.do(k.char == "y" ? "yes" : "no")
      return true
    }
    var was = _sel
    if (k.name == "up" || k.name == "left" || k.name == "wheelup" || (k.name == "tab" && k.shift)) {
      _sel = _sel > 0 ? _sel - 1 : n - 1
    } else if (k.name == "down" || k.name == "right" || k.name == "wheeldown" || k.name == "tab") {
      _sel = n > 0 ? (_sel + 1) % n : 0
    } else if (k.name == "enter" || k.char == " ") {
      go(_sel, false)
      return true
    } else if (k.name == "delete" || k.char == "d") {
      if (_sel >= 0 && _sel < n && _items[_sel][0] == "device") go(_sel, true)
      return true
    } else {
      return false
    }
    _note = ""
    if (_sel != was) _sure = null
    return true
  }
}

Windows.add("bluetooth", BluetoothWindow.new(), 200)
