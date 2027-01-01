// The window CLAUDE CODE ("claude window", SETTINGS under Programs, or typed into the search): whether this PC can be chosen on claude.ai/code, and what to
// do when it cannot. The kernel does the work in the background (src/kernel/claude.c), so the window can be closed.
import "silden" for Screen, Sys, Color, Text, Rect, Windows, Window, Later, Setting, Claude

class ClaudeWindow is Window {
  construct new() {
    super()
    _buttons = []
  }
  open(text) {
    _sel = 0
    _spots = []
    Sys.log("menu: claude")
  }
  // what can be done now: [what it says, what it does]
  choices(s) {
    var l = []
    if (s.state == "out" || s.state == "missing" || (!s.wanted && !s.up)) {
      l.add([s.state == "out" ? "SIGN IN" : "CONNECT", Fn.new { Later.show("claude connect") }])
    } else {
      if (s.up) l.add(["OPEN CLAUDE.AI/CODE", Fn.new { Later.run("claude web") }]) else l.add(["TRY NOW", Fn.new { Later.show("claude connect") }])
      l.add(["DISCONNECT", Fn.new { Setting.change("claude disconnect") }])
    }
    l.add(["CLAUDE CODE HERE", Fn.new { Later.show("claude") }])
    return l
  }
  draw(view) {
    var s = Claude.state
    var w = (Screen.cols - 2).min(66)
    var r = frame(((Screen.cols - w) / 2).floor, ((Screen.rows - 13) / 2).floor, w, 13, "CLAUDE CODE")
    var x = r.x + 2
    var y = r.y + 2
    var node = Color.node
    Screen.put(x, y, s.up ? "●" : "○", s.up ? Color.ok : (s.wanted ? Color.gw : Color.line), node)
    var t = s.seconds < 60 ? "" : (s.seconds < 7200 ? " for %((s.seconds / 60).floor) minutes" : " for %((s.seconds / 3600).floor) hours")
    Screen.text(x + 2, y, s.up ? Color.ok : Color.text, node, Text.cut(s.text + t, w - 6))
    if (s.more != "") Screen.text(x + 2, y + 1, Color.sub, node, Text.cut(s.more, w - 6))
    var l = Text.wrap(s.up ? "On claude.ai/code this PC can be chosen now, with the folder /home/projects. Sessions there work on this PC: in /home, and with the tools for Linux." :
      (s.wanted ? "This PC connects by itself after every start, and again when the connection is lost." : "Then claude.ai/code can work on this PC from any browser or phone: in /home, and with the tools for Linux. It asks you to sign in the first time."), w - 4)
    for (i in 0...l.count.min(3)) Screen.text(x, y + 3 + i, Color.sub, node, l[i])
    _buttons = choices(s)
    _sel = _sel.min(_buttons.count - 1)
    _spots = []
    var bx = x
    for (i in 0..._buttons.count) {
      _spots.add(Window.button(bx, y + 7, _buttons[i][0], i == _sel))
      bx = _spots[i].right + 1
    }
    Screen.text(x, r.bottom - 2, Color.line, node, "←→ choose   Enter does it   Esc closes")
  }
  go(i) {
    Windows.close()
    _buttons[i][1].call()
  }
  key(k) {
    if (k.name == "click") {
      for (i in 0..._spots.count) {
        if (Window.hit(_spots[i]) || (Sys.touch && Window.near(_spots[i]))) {
          go(i)
          return true
        }
      }
      return hit
    }
    if (k.name == "doubleclick") return hit
    var n = _buttons.count
    if (n == 0) return false
    if (k.name == "left" || k.name == "up" || (k.name == "tab" && k.shift)) {
      _sel = (_sel + n - 1) % n
    } else if (k.name == "right" || k.name == "down" || k.name == "tab") {
      _sel = (_sel + 1) % n
    } else if (k.name == "enter" || k.char == " ") {
      go(_sel)
    } else {
      return false
    }
    return true
  }
}

Windows.add("claude", ClaudeWindow.new(), 700)
