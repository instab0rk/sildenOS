// The menus of the top bar, and the power window in the middle of the screen (Start+P). The interface (ui.wren) says with Screen.hotspot where the parts
// of the bar are; a right-click, a click or a tap on one opens its menu here. What changes a setting is done with the command that the terminal has for it.
import "silden" for Screen, Sys, Color, Text, Rect, Term, Commands, Setting, Notes, Net, Day, Windows, Window, Popup, Later, Keys, Screens

class Menu is Popup {
  construct new() { super() }

  // ---- making them ----
  tell(name) { items.add([name, null]) }
  line() {
    if (items.count > 0 && items[-1] != null) items.add(null)
  }
  does(name, mark, what) { items.add([name, what, mark]) }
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
          if (w.connected) items.add([label, null, true]) else show(label, "wifi connect \"%(w.name)\"")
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
  // Firefox, Steam or Discord, by the icon
  program(name, start, quit) {
    tell(name)
    line()
    does("Open", false, start)
    if (name == "Steam") {
      line()
      for (p in ["Library", "Friends", "Store", "Downloads", "Settings"]) does(p, false, Fn.new { Later.run("steam show %(Text.lower(p))") })
      line()
    }
    does("Quit %(name)", false, Fn.new { Later.run(quit) })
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
    items = []
    if (part == "network") network()
    if (part == "load") load()
    if (part == "heat") heat()
    if (part == "battery") battery()
    if (part == "clock") clock()
    if (part == "firefox") program("Firefox", Fn.new { Sys.openFirefox() }, "browser close")
    if (part == "steam") program("Steam", Fn.new { Later.run("steam") }, "steam close")
    if (part == "discord") program("Discord", Fn.new { Later.run("discord") }, "discord close")
    if (part == "sharing") {
      tell("Discord sees screen %(Sys.sharing)")
      line()
      does("Stop sharing", false, Fn.new { Later.run("share stop") })
    }
    if (part == "bar") bar()
    place(Sys.mouseX - 2, 1)
  }
}

class Power is Window {
  construct new() {
    super()
    _choices = [["LOCK", "l", "lock", "Everything keeps running behind the password"], ["SLEEP", "s", "sleep", "Saves everything and switches off. Goes on next time"],
      ["RESTART", "r", "reboot now", "Closes everything and starts again"], ["POWER OFF", "p", "poweroff now", "Closes everything and switches off"], ["LOOK FOR KEYBOARDS", "k", "keyboard usb again", "When one that was just plugged in does not type"]]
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
    var r = frame((Screen.cols - w) / 2, (Screen.rows - 14) / 2, w, 14, "POWER")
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
    var b = Rect.new(r.x + 2, r.y + 10, _choices[4][0].count + 4, 1)       // there for the mouse alone: a new keyboard that stays dead
    Window.button(b.x, b.y, _choices[4][0], _sel == 4)
    _buttons.add(b)
    Screen.text(r.x + 2, r.y + 12, Color.sub, node, "←→ choose  Enter does it  Esc closes")
  }
  does(i) {
    _sel = i
    if (i == 0 && !Setting.has("lock-now")) {
      _note = "No password yet: SETTINGS, User and lock, makes one"
    } else if (i > 1 && i < 4 && Sys.unsaved && _asked != i) {
      _asked = i
      _note = "Unsaved changes in the editor: press again to lose them"
    } else {
      Windows.close()
      Sys.log("menu: %(_choices[i][0])")
      Later.run(_choices[i][2])
    }
  }
  choose(d) {
    _sel = (_sel + d) % 5
    _note = ""
    _asked = null
  }
  key(k) {
    if (k.name == "click" || k.name == "doubleclick") {
      for (i in 0..4) {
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
      for (i in 0..4) {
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

// Start+H: every key, as it is now
class Shortcuts is Window {
  construct new() { super() }
  open(text) {
    _top = 0
    _all = Keys.list(0).where {|k| k[2] != "" }.toList
  }
  draw(view) {
    var w = (Screen.cols - 6).min(100)
    var room = (_all.count).min(Screen.rows - 9)
    _top = _top.min(_all.count - room).max(0)
    var r = frame((Screen.cols - w) / 2, (Screen.rows - room - 6) / 2, w, room + 5, "KEYS")
    var wide = 0
    for (k in _all) wide = wide.max(k[2].count)
    wide = wide.min(w - 30)
    for (i in 0...room) {
      var k = _all[_top + i]
      Screen.text(r.x + 3, r.y + 2 + i, Color.hi, Color.node, Text.cut(k[2], wide))
      Screen.text(r.x + 5 + wide, r.y + 2 + i, Color.text, Color.node, Text.cut(k[1], w - wide - 8))
    }
    Screen.text(r.x + 3, r.bottom - 2, Color.sub, Color.node, Text.cut((room < _all.count ? "↑↓ more   " : "") + "E changes them   Esc closes   Those of the editor: type keys", w - 6))
  }
  key(k) {
    if (k.name == "up" || k.name == "wheelup") {
      _top = (_top - 1).max(0)
    } else if (k.name == "down" || k.name == "wheeldown") {
      _top = _top + 1
    } else if (k.name == "pageup" || k.name == "pagedown") {
      _top = (_top + (k.name == "pageup" ? -10 : 10)).max(0)
    } else if (Text.lower(k.char) == "e") {
      Windows.close()
      Later.run("config")
    } else {
      return false
    }
    return true
  }
}

// Discord asks for a screen (src/kernel/cast.c). Nothing is shown to it before one is chosen here; closing the window is a no
class ShareWindow is Window {
  construct new() { super() }
  open(text) {
    _sel = 0
    _all = Screens.all
  }
  draw(view) {
    var w = 62.min(Screen.cols)
    var r = frame((Screen.cols - w) / 2, (Screen.rows - _all.count - 7) / 2, w, _all.count + 7, "SHARE A SCREEN")
    Screen.text(r.x + 3, r.y + 2, Color.text, Color.node, Text.cut("Which screen may Discord, and those in the call, see?", w - 5))
    for (i in 0.._all.count) {
      var on = i == _sel
      var bg = on ? Color.input : Color.node
      var say = i == _all.count ? "None" : "Screen %(i + 1)   %(_all[i][0])   %(_all[i][1])x%(_all[i][2])" + (_all[i][4] ? "   this one" : "")
      Screen.fill(r.x + 1, r.y + 4 + i, w - 2, 1, " ", Color.text, bg)
      Screen.text(r.x + 3, r.y + 4 + i, on ? Color.hi : Color.text, bg, (on ? "> " : "  ") + Text.cut(say, w - 8))
    }
  }
  pick(i) {
    if (i < 0 || i > _all.count) return
    if (i < _all.count) Later.run("share screen %(i + 1)")
    if (i == _all.count) Windows.close()
  }
  key(k) {
    if (k.name == "up" || k.name == "wheelup") {
      _sel = (_sel - 1).max(0)
    } else if (k.name == "down" || k.name == "wheeldown" || k.name == "tab") {
      _sel = (_sel + 1).min(_all.count)
    } else if (k.name == "enter") {
      pick(_sel)
    } else if (k.name == "click" || k.name == "doubleclick") {
      if (!hit) return false
      pick(Sys.mouseY - rect.y - 4)
    } else {
      return false
    }
    return true
  }
}

Windows.add("share", ShareWindow.new())
Windows.add("shortcuts", Shortcuts.new())
Windows.add("menu", Menu.new())
Windows.add("power", Power.new())
