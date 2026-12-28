// The menus of the top bar, and the power window in the middle of the screen (Start+P). The interface (ui.wren) says with Screen.hotspot where the parts
// of the bar are; a right-click, a click or a tap on one opens its menu here. What changes a setting is done with the command that the terminal has for it.
import "silden" for Screen, Sys, Color, Text, Rect, Term, Commands, Setting, Notes, Net, Day, Windows, Window, Later

// what: null for a line that only tells something, otherwise a function. mark: true is so now
class Entry {
  construct new(name, mark, what) {
    _name = name
    _mark = mark
    _what = what
  }
  name { _name }
  mark { _mark }
  what { _what }
}

class Menu is Window {
  construct new() {
    super()
    _items = []
  }

  // ---- making them ----
  tell(name) { _items.add(Entry.new(name, false, null)) }
  line() {
    if (_items.count > 0 && _items[-1] != null) _items.add(null)
  }
  does(name, mark, what) { _items.add(Entry.new(name, mark, what)) }
  // a setting: name, its command, whether it is so now
  set(name, command, mark) { set(name, command, mark, name) }
  set(name, command, mark, say) { does(name, mark, Fn.new { Setting.change(command, say) }) }
  show(name, command) { does(name, false, Fn.new { Later.show(command) }) }
  settings(name, group) { does(name, false, Fn.new { Later.run("settings %(group)") }) }
  window(name, which) { does(name, false, Fn.new { Windows.open(which) }) }

  speeds() {
    var now = Setting.get("power")
    set("Speed: quiet and cool", "power quiet", now == "quiet")
    set("Speed: automatic", "power auto", now == "auto")
    set("Speed: as fast as it can", "power full", now == "full")
  }
  network() {
    var link = Sys.link
    tell(Text.cut(link[1], 40))
    tell(Sys.network + (link[2] >= 0 ? ", signal %(link[2])\%" : ""))
    line()
    if (Setting.has("wifi")) {
      var on = Setting.on("wifi")
      does("Wi-Fi on", on, Fn.new {
        Sys.status(Color.sub, "One moment ...")
        Setting.change("wifi on", "Wi-Fi on")
      })
      set("Wi-Fi off", "wifi off", !on)
      line()
      var names = []
      if (on) {
        for (w in Net.wifi) {                         // a network with several stations only once: the strongest
          if (w.name == "" || w.name.contains("\"") || names.contains(w.name) || names.count == 8) continue
          names.add(w.name)
          var label = "%(Text.cut(w.name, 32))  %((2 * (w.signal + 100)).min(100).max(0))\%"
          if (w.connected) _items.add(Entry.new(label, true, null)) else show(label, "wifi connect \"%(w.name)\"")
        }
      }
      show("Look for networks ...", "wifi connect")
      line()
    }
    show("Details of the connection", "net")
    var wall = Setting.on("firewall")
    set("Firewall", wall ? "firewall off" : "firewall on", wall, wall ? "The firewall is off until the next start" : "The firewall is on")
    does("NETWORK_TOOL", false, Fn.new { Later.run("network_tool") })
    line()
    settings("Network settings ...", "network")
  }
  load() {
    tell("Processor %(Sys.cpuUsage)\%, %(Sys.cpusBusy) of %(Sys.cpus) threads")
    tell("Memory %((Sys.memUsed / 1048576).floor) of %((Sys.memTotal / 1048576).floor) MB")
    line()
    does("SILDSCOPE: what is running", false, Fn.new { Later.run("sildscope") })
    show("List of what is running", "plist")
    line()
    speeds()
    line()
    settings("Power settings ...", "power")
  }
  heat() {
    tell("%(Sys.temperature)°C" + (Sys.fanSpeed == null ? "" : ", fan %(Sys.fanSpeed) turns a minute"))
    line()
    if (Setting.has("fan")) {
      var now = Setting.get("fan")
      set("Fan: automatic", "fan auto", now == "auto")
      set("Fan: extra cooling", "fan max", now == "max")
      set("Fan: only the laptop itself", "fan firmware", now == "firmware")
      line()
    }
    speeds()
    line()
    settings("Power settings ...", "power")
  }
  battery() {
    var b = Sys.battery
    if (b != null) {
      var m = b.minutes
      tell("%(b.percent)\%, " + (m >= 0 ? "%((m / 60).floor):%(Text.two(m % 60)) " + (b.charging ? "until full" : "left") : (b.charging ? "charging" : (b.onMains ? "on mains" : "on battery"))))
    }
    line()
    show("Details of the battery", "battery")
    line()
    speeds()
    line()
    var lid = Setting.get("lid")
    set("Closing the lid: sleep", "lid sleep", lid == "sleep")
    set("Closing the lid: nothing", "lid nothing", lid == "nothing")
    line()
    settings("Power settings ...", "power")
  }
  clock() {
    var t = Sys.time
    var up = (Sys.ticks / 60000).floor
    tell("%(Day.names[Day.weekday(Day.today)]) %(t.day) %(Day.months[t.month - 1]) %(t.year)")
    tell("Running for %((up / 60).floor):%(Text.two(up % 60)) hours")
    line()
    var notes = Notes.list
    for (i in 0...notes.count) does(notes[i], i < Sys.unread, Fn.new { Notes.open(i) })
    if (notes.count > 0) {
      set("Clear the notifications", "notify clear", false)
      line()
    }
    Notes.seen()
    window("Calendar and reminders ...", "calendar")
    if (Commands.has("clock")) show("Big clock", "clock")
    show("Is there a new version?", "update")
  }
  bar() {
    does("New terminal", false, Fn.new { Term.open() })
    window("Search ...", "search")
    if (Sys.firefoxTab) does("Firefox", false, Fn.new { Sys.openFirefox() })
    line()
    does("Overview of the PC", false, Fn.new { Later.run("settings overview") })
    window("Quick settings ...", "quick")
    set("Next wallpaper", "wallpaper next", false)
    settings("Themes and text ...", "appearance")
    settings("Settings ...", "")
    line()
    if (Setting.has("lock-now")) does("Lock", false, Fn.new { Later.run("lock") })
    window("Power ...", "power")
  }

  // ---- the window ----
  open(part) {
    _items = []
    if (part == "network") network()
    if (part == "load") load()
    if (part == "heat") heat()
    if (part == "battery") battery()
    if (part == "clock") clock()
    if (part == "bar") bar()
    _items = _items.take(Screen.rows - 4).toList
    if (_items.count > 0 && _items[-1] == null) _items.removeAt(-1)
    _wide = 0
    for (e in _items) {
      if (e != null) _wide = _wide.max(e.name.count + 7)
    }
    _x = Sys.mouseX - 2
    _sel = -1
    move(1)
    Sys.log("menu: %(_items[0].name)")
  }
  can(i) { i >= 0 && i < _items.count && _items[i] != null && _items[i].what != null }
  move(d) {
    var i = _sel + d
    while (i >= 0 && i < _items.count && !can(i)) i = i + d
    if (can(i)) _sel = i
  }
  draw(view) {
    var r = frame(_x, 1, _wide, _items.count + 2, null)
    for (i in 0..._items.count) {
      var e = _items[i]
      var y = r.y + 1 + i
      var on = i == _sel
      var bg = on ? Color.input : Color.node
      if (e == null) {
        Screen.fill(r.x + 1, y, r.w - 2, 1, "─", Color.line, Color.node)
        continue
      }
      Screen.fill(r.x + 1, y, r.w - 2, 1, " ", Color.text, bg)
      if (e.mark) Screen.put(r.x + 2, y, "•", Color.ok, bg)
      Screen.text(r.x + 4, y, e.what == null ? Color.sub : (on ? Color.hi : Color.text), bg, e.name)
    }
  }
  pick(i) {
    if (!can(i)) return
    Windows.close()
    Sys.log("menu: picks %(_items[i].name)")
    _items[i].what.call()
  }
  key(k) {
    if (k.name == "click" || k.name == "doubleclick") {
      if (hit) pick(Sys.mouseY - rect.y - 1) else Windows.close()
    } else if (k.name == "up" || k.name == "wheelup" || (k.name == "tab" && k.shift)) {
      move(-1)
    } else if (k.name == "down" || k.name == "wheeldown" || k.name == "tab") {
      move(1)
    } else if (k.name == "enter") {
      pick(_sel)
    } else {
      return false
    }
    return true
  }
}

class Power is Window {
  construct new() {
    super()
    _choices = [["LOCK", "l", "lock", "Everything keeps running behind the password"], ["SLEEP", "s", "sleep", "Saves everything and switches off. Goes on next time"],
      ["RESTART", "r", "reboot now", "Closes everything and starts again"], ["POWER OFF", "p", "poweroff now", "Closes everything and switches off"]]
  }
  open(text) {
    _sel = Setting.has("lock-now") ? 0 : 1
    _asked = null
    _note = ""
    Sys.log("menu: the power window")
  }
  draw(view) {
    var node = Color.node
    var narrow = Screen.cols < 72
    var w = narrow ? 58 : 67
    var r = frame((Screen.cols - w) / 2, (Screen.rows - 12) / 2, w, 12, "POWER")
    _buttons = []
    for (i in 0..3) {
      var b = Rect.new(r.x + 2 + i * (narrow ? 13 : 16), r.y + 2, narrow ? 13 : 15, 5)
      var on = i == _sel
      var bg = on ? Color.text : node
      var name = _choices[i][0]
      Screen.fill(b.x, b.y, b.w, b.h, " ", Color.text, bg)
      Screen.box(b.x, b.y, b.w, b.h, on ? Color.text : Color.line, bg, null)
      Screen.text(b.x + ((b.w - name.count) / 2).floor, b.y + 2, on ? Color.back : Color.text, bg, name)
      _buttons.add(b)
    }
    var s = Text.cut(_note != "" ? _note : _choices[_sel][3], w - 4)
    Screen.text(r.x + 2 + ((w - 4 - s.count) / 2).floor, r.y + 8, _note != "" ? Color.gw : Color.text, node, s)
    Screen.text(r.x + 2, r.y + 10, Color.sub, node, "←→ choose  Enter does it  Esc closes")
  }
  does(i) {
    _sel = i
    if (i == 0 && !Setting.has("lock-now")) {
      _note = "No password yet: SETTINGS, User and lock, makes one"
    } else if (i > 1 && Sys.unsaved && _asked != i) {
      _asked = i
      _note = "Unsaved changes in the editor: press again to lose them"
    } else {
      Windows.close()
      Sys.log("menu: %(_choices[i][0])")
      Later.run(_choices[i][2])
    }
  }
  choose(d) {
    _sel = (_sel + d) % 4
    _note = ""
    _asked = null
  }
  key(k) {
    if (k.name == "click" || k.name == "doubleclick") {
      for (i in 0..3) {
        if (Window.hit(_buttons[i])) {
          does(i)
          return true
        }
      }
      return hit
    }
    if (k.ctrl || k.alt) return false
    if (k.name == "left" || k.name == "up" || (k.name == "tab" && k.shift)) {
      choose(-1)
    } else if (k.name == "right" || k.name == "down" || k.name == "tab") {
      choose(1)
    } else if (k.name == "enter") {
      does(_sel)
    } else {
      for (i in 0..3) {
        if (Text.lower(k.char) == _choices[i][1]) {
          does(i)
          return true
        }
      }
      return false
    }
    return true
  }
}

Windows.add("menu", Menu.new())
Windows.add("power", Power.new())
