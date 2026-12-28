// The tab SYSTEM: an overview of the PC, and SETTINGS, everything that can be changed while it runs, sorted. Also quick settings (Start+A) and the window
// for the screens (Start+Shift+M).
// Every setting is changed with the command that the terminal has for it, so the two always agree, and the command saves it. What it is now comes from
// the kernel (src/kernel/settings.c). Another one: a line in Settings.all.
import "silden" for Screen, Sys, Color, Text, Rect, File, Programs, Commands, Term, Tabs, Timer, Setting, Screens, Windows, Window, Later

class Item {
  // group, name for Setting.get, what people read, the command (% is the new value), the words for it (or a range of numbers), what they are called here, help
  construct new(group, id, name, command, words, shown, help) {
    _group = group
    _id = id
    _name = name
    _command = command
    _words = words is String ? words.split("|") : words
    _shown = shown is String ? shown.split("|") : null
    _help = help
  }
  group { _group }
  id { _id }
  name { _name }
  command { _command }
  words { _words }
  help { _help }
  isNumber { _words is Range }
  isSwitch { _words is List && _words.count == 2 && _words[0] == "on" && (_words[1] == "off" || _words[1] == "mute") }
  isChoice { _words != null || _id == "theme" || _id == "wallpaper" || _id == "resolution" }
  // [does this PC have it, the word]
  value { _id == "program" ? [true, Settings.boots(_name) ? "on" : "off"] : Setting.get_(_id) }
  // what the word is called for people
  say(word) {
    if (_id == "size") return word == "auto" ? "auto (%(Sys.fontSize))" : "%(Sys.fontSize)"
    if (_id == "lock-now" && word == "") return "Enter"
    if (!(_words is List) || _shown == null) return word
    var i = _words.indexOf(word)
    return i < 0 ? word : _shown[i]
  }
  // the word after or before the one that is in force; null when there is none
  next(d) {
    var now = value[1]
    if (_id == "theme") {
      var l = Sys.themes
      return l[(l.indexOf(now).max(0) + d) % l.count]
    }
    if (_id == "wallpaper") return d > 0 ? "next" : "back"
    if (_words is Range) {
      var n = Num.fromString(now) + d * (_words.to >= 100 ? 5 : 1)
      if (_words.to < 100 && (n < _words.from || n > _words.to)) return null
      return "%(n.max(_words.from).min(_words.to))"
    }
    if (_words == null) return null
    var i = _words.indexOf(now)
    if (i < 0) i = d > 0 ? -1 : 0
    while (true) {
      i = (i + d) % _words.count
      // all tab names need 86 columns
      if (_id != "size" || _words[i] == "auto" || Screen.width / (Num.fromString(_words[i]) / 2) >= 86) return _words[i]
    }
  }
  line(word) { _command.replace("\%", word) }
  // changes it. page: SETTINGS shows the answer itself; otherwise it goes to the bottom line
  change(d, page) {
    var word = next(d)
    if (word == null) return
    if (page) {
      Setting.change(line(word))
    } else {
      Setting.change(line(word), "%(_name): %(say(word))")
    }
  }
}

class Settings {
  static groups { ["Appearance", "Screens", "Mouse and touchpad", "Keyboard", "Sound", "Power and cooling", "Network and updates", "Browser", "User and lock", "Start with the PC"] }
  static words { ["appearance", "screens", "mouse", "keyboard", "sound", "power", "network", "browser", "lock", "start"] }
  static all {
    if (__all != null) return __all
    __all = [
      Item.new(0, "theme", "Theme", "theme \%", null, null, "The colors of everything. F12 takes the next one; E here opens themes.wren, where you can make your own"),
      Item.new(0, "wallpaper", "Wallpaper", "wallpaper \%", null, null, "Behind the terminals. Start+Shift+W takes the next one; your pictures go into /home/pictures/wallpapers"),
      Item.new(0, "size", "Text size", "font \%", "auto|14|16|18|20|22|24|28|32|36|40|48", null, "In pixels; auto fits it to the screen. Also Ctrl with + - and 0, or two fingers"),
      Item.new(0, "video", "Drawing", "video \%", "fast|safe", "fast|safe, through the firmware", "Safe is slower. Only for a screen that shows rubbish"),
      Item.new(0, "toasts", "Notifications", "notify \%", "on|off", "come up in the corner|only go into the list", "The list is in the menu of the clock. Warnings always come up"),
      Item.new(0, "brightness", "Brightness", "brightness \%", 1..100, null, "Of the screen, if the firmware of the PC offers it"),
      Item.new(1, "monitor", "Monitor", "monitor \%", "beside|both|only|laptop", "beside the laptop|the same on every screen|only the monitor|only the laptop", "A second screen, at USB-C or HDMI. Also Start+M"),
      Item.new(1, "side", "It stands", "monitor beside \%", "right|above|left|below", "to the right|above|to the left|below", "The pointer goes over to it there. In the picture a screen can be moved with the pointer or a finger"),
      Item.new(1, "main", "Main screen", "monitor main \%", "laptop|monitor", "the laptop|the monitor", "The login page and the terminals come there first"),
      Item.new(1, "monitor-window", "In a window", "monitor window", null, null, "Enter opens this as a window; it also looks for a monitor that was plugged in later. Also Start+Shift+M"),
      Item.new(1, "resolution", "Resolution", null, null, null, "Of the screen that this is on. Choose with the arrows, then press Enter. It goes back by itself if the screen stays dark"),
      Item.new(1, "turn-auto", "Turns by itself", "monitor turn auto \%", "on|off", null, "The laptop's own picture, when it is folded into a tent or a tablet and back. By the sensors of the laptop; hardware shows what they say"),
      Item.new(1, "turn", "Upside down", "monitor turn \%", "on|off", null, "The laptop's own screen, for standing it up like a tent or folding it. Touch turns with it. Also Start+T, and quick settings"),
      Item.new(4, "mute", "Sound", "volume \%", "on|mute", "on|off", "Of everything. Also the key for it on the laptop"),
      Item.new(4, "volume", "Volume", "volume \%", 0..100, null, "Also the keys for it on the laptop, and volume in the terminal"),
      Item.new(4, "blips", "Notifications", "sound blips \%", "on|off", "make a sound|are silent", "The tone when a message comes up in the corner"),
      Item.new(4, "jingle", "Jingle", "sound jingle \%", "on|off", "plays when sildenOS starts|off", "Four seconds like from a synthesizer of the eighties"),
      Item.new(2, "pointer", "Pointer", "mouse \%", "on|off", null, "Off: no mouse, touchpad or touch at all. The keyboard brings it back"),
      Item.new(2, "speed", "Pointer speed", "mouse speed \%", 1..40, null, "How far the pointer goes, for the mouse and the touchpad"),
      Item.new(2, "scroll", "Scroll direction", "mouse scroll \%", "natural|classic", "natural: the text follows the fingers|classic: the fingers move the window", "For two fingers on the touchpad"),
      Item.new(2, "scroll-speed", "Scroll speed", "mouse scroll \%", 1..40, null, "For two fingers on the touchpad"),
      Item.new(2, "gestures", "Gestures", "mouse gestures \%", "on|off", null, "Two fingers scroll and pinch. Off: the touchpad is a simple mouse"),
      Item.new(2, "touchpad", "Touchpad", "mouse touchpad \%", "on|off", null, "sildenOS's own touchpad driver"),
      Item.new(2, "firmware-mice", "Firmware's mice", "mouse firmware \%", "on|off", null, "Mice that the PC's firmware drives, such as USB mice"),
      Item.new(3, "layout", "Layout", "keymap \%", "no|us", "Norwegian|US", "What the keys write"),
      Item.new(3, "keyboard", "Laptop keyboard", "keyboard \%", "own|firmware", "sildenOS's own driver|the firmware's driver", "The own driver knows every key of the layout and Start. For USB: keyboard usb own or firmware, in the terminal"),
      Item.new(5, "power", "Speed", "power \%", "auto|quiet|full", "auto: quick, but cool|quiet: cool and silent, slower|full: as fast as the heat allows", "What the processor may do"),
      Item.new(5, "fan", "Fan", "fan \%", "auto|max|firmware", "auto: extra cooling when hot|max: extra cooling all the time|only the laptop itself", "The laptop runs its fan by itself; sildenOS can ask for more"),
      Item.new(5, "lid", "Closing the lid", "lid \%", "sleep|nothing", "saves everything and switches off|does nothing", "Opening it starts where you left off, if the firmware has Flip to Start on"),
      Item.new(5, "cores", "Processor threads", "cores \%", "all|cores|off", "all|one on every core|only the main core", "All is the fastest"),
      Item.new(6, "wifi", "Wi-Fi", "wifi \%", "on|off", null, "On joins the saved network by itself. Switching it on can take some seconds"),
      Item.new(6, "bluetooth", "Bluetooth", "bluetooth \%", "on|off", null, "For keyboards and mice. What is paired comes back by itself"),
      Item.new(6, "bluetooth-window", "Bluetooth devices", "bluetooth window", null, null, "Enter opens the window for pairing keyboards and mice. Also Start+K"),
      Item.new(6, "wifi-choose", "Choose a network", "!wifi connect", null, null, "Enter looks for networks and asks for the password, in the terminal"),
      Item.new(6, "country", "Wi-Fi country", "wifi country \%", "NO|SE|DK|FI|IS|DE|FR|NL|GB|US", "Norway|Sweden|Denmark|Finland|Iceland|Germany|France|Netherlands|United Kingdom|United States", "Every country has its own rules for channels and power. Another one: wifi country XX"),
      Item.new(6, "firewall", "Firewall", "firewall \%", "on|off", "on|off until the next start", "What may pass: type firewall in the terminal"),
      Item.new(6, "updates", "Look for updates", "update notify \%", "on|off", "once a day|never", "Only says that there is a new version. update installs it"),
      Item.new(7, "browser", "Browser (F5)", "browser \%", "firefox|silden", "Firefox|SildenWeb", "SildenWeb is small and starts at once; Firefox can do everything"),
      Item.new(7, "firefox-boot", "Start Firefox with the PC", "browser boot \%", "on|off", null, "It is ready sooner then, but takes memory"),
      Item.new(7, "share", "Firefox may use", "browser share \%", "home|downloads|off", "/home|only /home/downloads|none of your files", "Counts from the next start of Firefox"),
      Item.new(7, "js", "JavaScript in SildenWeb", "js \%", "on|off", null, "From the next page on. Firefox has its own settings"),
      Item.new(8, "lock-after", "Lock by itself", "lock after \%", "off|1|2|5|10|15|30|60", "never|after 1 minute|after 2 minutes|after 5 minutes|after 10 minutes|after 15 minutes|after 30 minutes|after an hour", "When nobody uses the PC"),
      Item.new(8, "lock-now", "Lock now", "lock", null, null, "Enter locks the PC. Also Start+L"),
      Item.new(8, "password", "Password", "user password", null, null, "Enter opens the form"),
      Item.new(8, "name", "User name", "user name", null, null, "Enter opens the form")
    ]
    return __all
  }
  static find(id) { all.where {|i| i.id == id }.toList[0] }
  static group(g) { g == 9 ? programs : all.where {|i| i.group == g }.toList }

  // the programs, and which of them start with the PC
  static programs {
    if (__programs == null) {
      __programs = Programs.names.map {|n| Item.new(9, "program", n, "programs boot \"%(n)\" \%", "on|off", "starts with the PC|only when you open it", "Programs in /home/programs") }.toList
    }
    return __programs
  }
  static boots(name) {
    if (__boots == null) __boots = Text.lower(File.read("/silden/programs.cfg") || "").replace("\r", "").split("\n")
    return __boots.contains(Text.lower(name))
  }
  static forget() {                                   // they may have changed
    __programs = null
    __boots = null
  }
}

// a bar of 20 parts
class Bar {
  static draw(x, y, value, most, color, back) {
    var n = (value * 20 / most).floor.max(1)
    for (i in 0...20) Screen.put(x + i, y, i < n ? "█" : "░", color, back)
  }
}

// The picture of the screens: how they stand. One can be taken with the pointer or a finger and let go on another side of the other one.
class Picture {
  construct new() {
    _hold = null
    _boxes = []
    _at = 0
  }
  one(i, r, bg) {
    var s = _screens[i]
    if (_hold == i) bg = Color.input
    var f = s[4] ? Color.hi : (s[5] ? Color.text : Color.line)
    var w = r.w - 4
    Screen.fill(r.x, r.y, r.w, r.h, " ", Color.text, bg)
    Screen.box(r.x, r.y, r.w, r.h, f, bg, null)
    var lines = [s[0]]
    if (r.h > 3) lines.add("%(s[1])x%(s[2])")
    if (r.h > 4) lines.add(!s[5] ? "dark" : (_screens.count < 2 ? "" : (Screens.shows == "beside" ? (s[3] ? "main screen" : "its own") : (Screens.shows == "both" ? "the same picture" : ""))))
    for (k in 0...lines.count) Screen.text(r.x + 2, r.y + 1 + k, k == 0 && f != Color.line ? f : (k == 2 ? (s[5] ? Color.ok : Color.line) : Color.sub), bg, Text.cut(lines[k], w))
    if (r.h > 5 && Screens.split) {
      var tab = s[4] ? Sys.tab : Screens.otherTab
      Screen.text(r.x + 2, r.bottom - 2, Color.sub, bg, Text.cut(tab == "TERMINAL" ? "TERMINALS" : tab, w))
    }
  }
  draw(r, bg) {
    _r = r
    _at = Sys.ticks
    _screens = [Screens.at(0), Screens.at(1)].where {|s| s != null }.toList
    _boxes = []
    Screen.fill(r.x, r.y, r.w, r.h, " ", Color.text, bg)
    if (r.w < 20 || r.h < 5 || _screens.count == 0) return
    var two = _screens.count > 1
    var side = Screens.side
    var up = side == "above" || side == "below"
    var a = _screens[0]
    var b = _screens[-1]
    var w = !two ? a[1] : (up ? a[1].max(b[1]) : a[1] + b[1])
    var h = !two ? a[2] : (up ? a[2] + b[2] : a[2].max(b[2]))
    var s = (w / r.w).floor.max((h / 2 / r.h).floor) + 1   // pixels to a column; a letter is twice as high as wide
    if (!two) s = s * 1.5
    var size = _screens.map {|x| [(x[1] / s).floor.max(14), (x[2] / 2 / s).floor.max(3)] }.toList
    var mid = Fn.new {|from, room, n| from + ((room - n) / 2).floor }
    if (!two) {
      _boxes = [Rect.new(mid.call(r.x, r.w, size[0][0]), mid.call(r.y, r.h, size[0][1]), size[0][0], size[0][1])]
    } else {
      var first = side == "right" || side == "below" ? 0 : 1        // the left or the upper one
      var pos = up ? mid.call(r.y, r.h, size[0][1] + size[1][1]) : mid.call(r.x, r.w, size[0][0] + size[1][0])
      _boxes = [null, null]
      for (i in [first, 1 - first]) {
        var z = size[i]
        _boxes[i] = up ? Rect.new(mid.call(r.x, r.w, z[0]), pos, z[0], z[1]) : Rect.new(pos, mid.call(r.y, r.h, z[1]), z[0], z[1])
        pos = pos + (up ? z[1] : z[0])
      }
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
  static move(side) {
    if (side == Screens.side) return
    Sys.log("screens: the monitor goes " + (side == "right" || side == "left" ? "to the " : "") + side)
    Screens.place(side)
  }
  // the keys "drag" and "drop". true: that was for the picture
  key(k) {
    if (k.name == "drop") {
      if (_hold == null) return false
      var b = _boxes[_hold]
      var o = _boxes[1 - _hold]
      var x = ((Sys.mouseX - _dx + b.w / 2) * 2 - o.x * 2 - o.w) / (o.w + b.w)
      var y = ((Sys.mouseY - _dy + b.h / 2) * 2 - o.y * 2 - o.h) / (o.h + b.h)
      var side = x.abs >= y.abs ? (x < 0 ? "left" : "right") : (y < 0 ? "above" : "below")
      if (_hold == 0) side = { "left": "right", "right": "left", "above": "below", "below": "above" }[side]
      _hold = null
      Picture.move(side)
      return true
    }
    if (k.name != "drag") return false
    if (_hold != null) return true
    if (_boxes.count < 2 || Sys.ticks - _at > 1500) return false
    var x = Sys.dragX
    var y = Sys.dragY
    for (i in 0..1) {
      var b = _boxes[i]
      if (x >= b.x && y >= b.y && x < b.right && y < b.bottom) {
        _hold = i
        _dx = x - b.x
        _dy = y - b.y
        return true
      }
    }
    return false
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
    var room = (v.bottom - 5 - y).max(1)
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
    var hy = v.bottom - 4
    if (hy > y + 9) {
      if (item != null) Screen.text(x, hy, Color.sub, Text.cut(item.help, end - x))
      Screen.text(x, hy + 1, _note[0], Text.cut(_note[1], end - x))
    } else {
      Screen.text(ox + 1, v.bottom - 2, _note[0], Text.cut(_note[1], end - ox - 1))
    }
    if (_group == 1) {
      var py = y + n.max(10) + 1
      if (v.bottom - 5 - py < 5) py = y + n + 1
      var ph = (v.bottom - 5 - py).min(12)
      if (ph >= 5) _picture.draw(Rect.new(ox + 1, py, (end - ox - 2).min(80), ph), Color.back)
    }
    if (_group == 0 && y + n + 7 < v.bottom - 5) {
      var names = ["Back", "Node", "Text", "Sub", "Line", "Inet", "Gw", "Pc", "Ok", "Unk", "Bad", "Hi", "Input"]
      var cx = ox + 1
      var cy = y + n + 2
      for (k in 0...names.count) {
        if (cx + 14 > end) {
          cx = ox + 1
          cy = cy + 1
        }
        if (cy >= v.bottom - 5) break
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
      _note = [Color.sub, "Choose another one with the arrows first"]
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
    _rows = ["mute", "volume", "brightness", "turn", "wifi", "bluetooth", "theme", "wallpaper", "size", "power", "fan", "toasts", "firewall"].where {|id| Setting.has(id) }.map {|id| Settings.find(id) }.take(Screen.rows - 8).toList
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
    _items = []
  }
  open(text) {
    _sel = 0
    _note = ""
    Sys.log("menu: the screens")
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
    var w = (Screen.cols - 2).min(66)
    var two = Screens.at(1) != null
    var high = 11.min(Screen.rows - 14).max(5)
    var r = frame((Screen.cols - w) / 2, (Screen.rows - high - 13) / 2, w, high + (two ? 12 : 8), "SCREENS")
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
      for (b in [["beside", "BESIDE EACH OTHER"], ["both", "THE SAME"], ["laptop", "LAPTOP"], ["only", "MONITOR"]]) e = button(b[0], 1, e, y, b[1], now == b[0])
      y = y + 2
      Screen.text(x, y, Color.sub, node, "Main")
      e = button("main laptop", 2, x + 7, y, "LAPTOP", now == "beside" && !Screens.monitorIsMain)
      e = button("main monitor", 2, e, y, "MONITOR", now == "beside" && Screens.monitorIsMain)
      if (now == "beside") button("swap", 2, e + 2, y, "CHANGE THE WORKSPACES OVER", false)
      y = y + 2
    }
    var e = button("turn", 3, x, y, Screens.turned ? "LAPTOP IS UPSIDE DOWN" : "TURN THE LAPTOP'S PICTURE", Screens.turned)
    if (!two) button("find", 3, e, y, "LOOK FOR A MONITOR", false)
    if (_sel >= _items.count) _sel = 0
    Screen.text(x, y + 2, _note != "" ? Color.gw : Color.sub, node, Text.cut(_note != "" ? _note : (two ? "Move a screen: pointer, finger or the arrow keys" : "There is one screen. Plug a monitor in, then look for it"), w - 6))
    Screen.text(x, y + 3, Color.sub, node, Text.cut(two && Screens.shows == "beside" ? "Start+Tab: the other screen   Start+O: changes them over" : "Tab: next   Enter: use it   Esc: close", w - 6))
  }

  back() {
    _until = null
    Screens.main(_was[1])
    Screens.show(_was[0])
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
    if (what == "main laptop" || what == "main monitor") {
      Screens.main(what == "main monitor")
      if (Screens.shows != "beside") _note = "It counts when they are beside each other"
      Sys.log("screens: %(what)")
    } else if (what == "turn") {
      Screens.turn()
    } else if (what == "swap") {
      Screens.swap()
    } else if (what == "find") {
      Windows.close()
      Later.show("monitor find")
    } else if (what == "keep") {
      _until = null
      Screens.save()
      _note = "Kept, also for the next start"
      Sys.status(Color.text, "Ready")
      _sel = 0
      Sys.log("screens: kept")
    } else if (what == "back") {
      back()
    } else if (what != "picture" && what != Screens.shows) {
      _was = [Screens.shows, Screens.monitorIsMain]
      Sys.log("screens: shows " + ({ "both": "the same", "only": "monitor" }[what] || what))
      if (!Screens.show(what)) {
        _note = "That screen does not take a picture"
        return
      }
      _until = Sys.ticks + 12000
      _sel = 1
      Windows.open("screens", "again")
      tick()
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
      if (Screens.at(1) != null) Picture.move(arrow) else if (k.name == "down") _sel = 1
    } else if (k.name == "left" || k.name == "right") {
      var i = _sel + (k.name == "left" ? -1 : 1)
      if (i > 0 && i < n) _sel = i
    } else {
      var d = k.name == "up" ? -1 : 1
      var row = _items[_sel][1] + d
      while (row >= 0 && row < 4) {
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
    if (Settings.words[i].startsWith(Text.lower(w))) return TheSystem.show(i)
  }
  Term.print("usage: settings [" + Settings.words.join(" | ") + "]")
}
