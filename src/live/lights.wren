// The window LIGHTS ("lights window", or typed into the search): the lights in the case (src/kernel/rgb.c). Everything in it is done with the command lights.
import "silden" for Screen, Sys, Color, Text, Rect, Windows, Window, Later

class Lights {
  static state { Sys.lightsState }
  static zones { Sys.lights }
  static theme { Sys.lightsTheme }
  static walk { Sys.lightsWalk }
}

class LightsWindow is Window {
  construct new() {
    super()
    _colors = [["red", "ff0000"], ["orange", "ff5000"], ["yellow", "ffb000"], ["green", "00ff20"], ["cyan", "00ffd0"], ["blue", "0040ff"], ["purple", "8000ff"], ["pink", "ff0090"], ["white", "ffffff"]]
    _effects = ["static", "fade", "pulse", "blink", "cycle", "wave", "random", "off"]
  }
  open(text) {
    _sel = 0                                          // 0: all of them, otherwise the zone
    _hits = []
    Sys.log("menu: lights")
  }
  who { _sel == 0 ? "all" : "%(_sel)" }
  // the zone whose values are shown and changed
  one { _zones[(_sel - 1).max(0)] }
  static color(hex, colors) {
    for (c in colors) if (c[1] == hex) return c[0]
    return hex
  }
  // what is known about how many LEDs there are
  static count(z) {
    if (z[5] < 0) return "one colour for all of it"
    if (z[5] == 0) return "LEDs: not known yet"
    return "%(z[5]) LEDs" + (z[6] == 1 ? ", found" : (z[6] == 2 ? ", measured" : "")) + (z[7].count > 1 ? ": " + z[7].join(" + ") : "")
  }
  word(x, y, label, on, what) {
    Screen.text(x, y, on ? Color.back : Color.text, on ? Color.text : Color.node, " %(label) ")
    _hits.add([Rect.new(x, y, label.count + 2, 1), what])
    return x + label.count + 3
  }
  draw(view) {
    var state = Lights.state
    var node = Color.node
    var w = 78.min(Screen.cols)
    _hits = []
    _zones = Lights.zones
    if (state[0] < 0) {
      var r = frame((Screen.cols - w) / 2, Screen.rows / 3, w, 5, "LIGHTS")
      Screen.text(r.x + 3, r.y + 2, Color.text, node, Text.cut("No lights: " + state[1], w - 6))
      return
    }
    if (state[0] == 2) return measure(w)
    var r = frame((Screen.cols - w) / 2, (Screen.rows - 18) / 2, w, 18, "LIGHTS")
    var x = r.x + 3
    Screen.text(x, r.y + 1, Color.sub, node, Text.cut(state[1], 30))
    for (i in 0.._zones.count) {
      var on = i == _sel
      var bg = on ? Color.input : node
      var y = r.y + 3 + i
      Screen.fill(r.x + 1, y, w - 2, 1, " ", Color.text, bg)
      var say = "ALL"
      if (i > 0) {
        var z = _zones[i - 1]
        say = Text.left(z[0], 11) + Text.left(z[1], 8) + Text.left(z[1] == "off" ? "" : LightsWindow.color(z[2], _colors), 8) + Text.left("%(z[4])\%", 6) + LightsWindow.count(z)
      }
      Screen.text(x, y, on ? Color.hi : Color.text, bg, Text.cut((on ? "> " : "  ") + say, w - 6))
      _hits.add([Rect.new(r.x + 1, y, w - 2, 1), Fn.new { _sel = i }])
    }
    var z = one
    var y = r.y + 9
    var at = x
    for (e in _effects) at = word(at, y, e, _sel > 0 && z[1] == e, Fn.new { Later.run("lights %(who) %(e)") })
    at = x
    for (c in _colors) at = word(at, y + 2, c[0], _sel > 0 && !Lights.theme && z[2] == c[1], Fn.new { Later.run("lights %(who) %(z[1] == "off" ? "static" : z[1]) %(c[1])") })
    at = word(x, y + 3, "the colour of the theme", Lights.theme, Fn.new { Later.run("lights theme %(Lights.theme ? "off" : "on")") })
    at = word(x, y + 5, "ask how many LEDs there are", false, Fn.new { Later.run("lights scan") })
    at = word(at, y + 5, "measure it", false, Fn.new { walk_() })
    Screen.text(x, r.bottom - 2, Color.sub, node, Text.cut(state[0] == 1 ? "The strips and fans are being asked ..." : "↑↓ choose  ←→ effect  C colour  + - brightness  S speed  A ask  M measure", w - 6))
  }
  walk_() {
    if (_sel == 0 || _sel > 3) {
      Sys.status(Color.gw, "First choose ARGB 1, 2 or 3: one header is measured at a time")
    } else {
      Later.run("lights walk %(_sel)")
    }
  }
  // the white LED stands on the last one
  measure(w) {
    var k = Lights.walk
    var r = frame((Screen.cols - w) / 2, 2, w, 9, "HOW MANY LEDS?")
    Screen.text(r.x + 3, r.y + 2, Color.text, Color.node, Text.cut("%(_zones[k[0]][0]): look into the case. One LED is white, those before it are blue.", w - 6))
    Screen.text(r.x + 3, r.y + 3, Color.text, Color.node, Text.cut("Move the white one until it stands on the very last LED.", w - 6))
    Screen.text(r.x + 3, r.y + 5, Color.hi, Color.node, "LED %(k[1])")
    Screen.text(r.x + 3, r.y + 7, Color.sub, Color.node, Text.cut("←→ one   PgUp PgDn ten   Enter that is the last one   Esc leave it", w - 6))
  }
  key(k) {
    var state = Lights.state[0]
    if (state < 0) return false
    if (state == 2) {
      var now = Lights.walk
      var step = { "right": 1, "left": -1, "up": 1, "down": -1, "wheelup": 1, "wheeldown": -1, "pageup": 10, "pagedown": -10 }[k.name]
      if (step != null) {
        Later.run("lights walk %(now[0] + 1) %((now[1] + step).max(1).min(256))")
      } else if (k.name == "enter") {
        Later.run("lights walk ok")
      } else if (k.name == "escape") {
        Later.run("lights walk off")
      }
      return true                                     // nothing else until it is done
    }
    var z = one
    if (k.name == "click" || k.name == "doubleclick") {
      if (!hit) return false
      var what = null
      for (h in _hits) if (Window.hit(h[0])) what = h[1]
      if (what != null) what.call()
    } else if (k.name == "up" || k.name == "wheelup") {
      _sel = (_sel - 1).max(0)
    } else if (k.name == "down" || k.name == "wheeldown") {
      _sel = (_sel + 1).min(_zones.count)
    } else if (k.name == "right" || k.name == "left") {
      var i = _effects.indexOf(z[1]) + (k.name == "right" ? 1 : -1)
      Later.run("lights %(who) %(_effects[(i + _effects.count) % _effects.count])")
    } else if (k.char == "c") {
      var i = 0
      for (j in 0..._colors.count) if (_colors[j][1] == z[2]) i = j + 1
      Later.run("lights %(who) %(z[1] == "off" ? "static" : z[1]) %(_colors[i % _colors.count][1])")
    } else if (k.char == "+" || k.char == "-") {
      Later.run("lights %(who) bright %((z[4] + (k.char == "+" ? 10 : -10)).max(0).min(100))")
    } else if (k.char == "s") {
      Later.run("lights %(who) speed %(z[3] % 10 + 1)")
    } else if (k.char == "a") {
      Later.run("lights scan")
    } else if (k.char == "m") {
      walk_()
    } else {
      return false
    }
    return true
  }
}

Windows.add("lights", LightsWindow.new(), 400)
