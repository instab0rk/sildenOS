// The config folder, /home/config. The file sildenOS.conf in it says how sildenOS should be: other keys, the settings, colors of your own, and what to run
// at the start. It counts as soon as it is saved, and it stays when sildenOS is updated or a snapshot is taken back.
// When something that is in the file is changed in another way (SETTINGS, a command, F12), its line in the file is changed too, so the two always agree.
import "silden" for Sys, Color, Text, File, Term, Commands, Timer, Setting, Screens, Themes, Keys, Later, Notes
import "/src/config/settings" for Settings

class Line {
  construct new(number, section, name, value) {
    _number = number
    _section = section
    _name = name
    _value = value
  }
  number { _number }
  section { _section }
  name { _name }
  value { _value }
  value=(v) { _value = v }
}

class Config {
  static folder { "/home/config" }
  static path { "/home/config/sildenOS.conf" }

  // [section], name = value, and what comes after "# " is a note
  static read(text) {
    var out = []
    var section = ""
    var n = 0
    for (raw in text.replace("\r", "").split("\n")) {
      n = n + 1
      var s = raw.replace("\t", " ").trim()
      if (s == "" || s.startsWith("#") || s.startsWith("//")) continue
      var note = s.indexOf(" # ")
      if (note > 0) s = s[0...note].trim()
      if (s.startsWith("[")) {
        section = Text.lower(s.replace("[", "").replace("]", "").trim())
        if (!Config.known(section)) __bad.add([n, "there is no section [%(section)]"])
        continue
      }
      var eq = s.indexOf("=", 1)
      if (eq < 1) {
        __bad.add([n, "\"%(Text.cut(s, 30))\" needs a = "])
        continue
      }
      out.add(Line.new(n, section, s[0...eq].trim(), s[eq + 1..-1].trim()))
    }
    return out
  }
  static known(section) { ["keys", "editor keys", "start"].contains(section) || Settings.words.contains(section) || section.startsWith("theme ") }

  // what is new in the file counts now. first: at the start of the PC
  static apply(first) {
    var text = File.read(path)
    if (text == null) {
      if (!first || Sys.readonly) return
      text = template
      if (File.exists(folder) == 0) File.makeDir(folder)
      File.write(path, text)
    }
    if (text == __text) return
    __text = text
    __bad = []
    __still = []
    __base = {}
    __mine = {}
    __lines = read(text)
    keys_()
    themes_()
    for (l in __lines) {
      if (Settings.words.contains(l.section)) setting_(l)
      if (l.section == "" ) __bad.add([l.number, "this belongs under a section, such as [appearance]"])
      if (l.section == "start") {
        if (Text.lower(l.name) != "run") {
          __bad.add([l.number, "here it is: run = a command"])
        } else if (first) {
          Later.show(l.value)
        }
      }
    }
    __serial = __serial + 1
    var mine = __serial
    Timer.after(4000) {                               // by now it is so, or it does not work on this PC
      if (mine == __serial) settle()
    }
    if (!first && __bad.count == 0) Sys.status(Color.ok, "Config: applied")
    tell()
  }
  static tell() {
    if (__bad.count == 0) return
    var b = __bad[0]
    Sys.log("config: line %(b[0]): %(b[1])")
    Notes.send(Color.bad, "config check", "Config", "Line %(b[0]): %(b[1])" + (__bad.count > 1 ? ", and %(__bad.count - 1) more" : ""))
  }

  // ---- keys ----
  static keys_() {
    Keys.clear()
    for (l in __lines) {
      var scope = l.section == "keys" ? 0 : (l.section == "editor keys" ? 1 : -1)
      if (scope < 0) continue
      var wrong = Keys.set(scope, l.name, l.value)
      if (wrong == null && !Keys.run(scope, l.name, l.value)) wrong = "\"%(l.name)\" is neither a key nor something that has one. The command  config keys  lists them"
      if (wrong != null && wrong != "") __bad.add([l.number, wrong])
    }
  }

  // ---- themes ----
  static colors {
    return [["background", "back"], ["window", "node"], ["text", "text"], ["dim", "sub"], ["lines", "line"], ["light", "inet"], ["accent", "gw"], ["second", "pc"],
      ["good", "ok"], ["faint", "unk"], ["bad", "bad"], ["bright", "hi"], ["chosen", "input"]]
  }
  static color(s) {                                   // "#ffb000" as a number, or null
    if (s.startsWith("#")) s = s[1..-1]
    if (s.bytes.count != 6) return null
    var n = 0
    for (c in Text.lower(s)) {
      var d = "0123456789abcdef".indexOf(c)
      if (d < 0) return null
      n = n * 16 + d
    }
    return n                                          // Num.fromString knows no "0x" here (strtod in lib.c)
  }
  static themes_() {
    var name = ""
    var c = null
    var scan = 46
    __themes = []
    for (l in __lines) {
      if (!l.section.startsWith("theme ")) continue
      var n = Text.cut(l.section[6..-1].trim(), 15)
      if (n != name) {
        if (c != null) add_(name, scan, c)
        name = n
        var from = Themes.get("amber")
        c = from[0]
        scan = from[1]
      }
      var key = Text.lower(l.name)
      if (key == "based on") {
        var from = Themes.get(l.value)
        if (from == null) {
          __bad.add([l.number, "there is no theme \"%(l.value)\""])
        } else {
          c = from[0]
          scan = from[1]
        }
      } else if (key == "scan lines") {
        var v = Num.fromString(l.value)
        if (v == null || v < 0 || v > 255) __bad.add([l.number, "scan lines: 0 (none) to 255"]) else scan = v
      } else {
        var i = null
        for (k in 0...colors.count) {
          if (colors[k][0] == key) i = k
        }
        var v = color(l.value)
        if (i == null) {
          __bad.add([l.number, "\"%(l.name)\" is no color of a theme: " + colors.map {|x| x[0] }.join(", ")])
        } else if (v == null) {
          __bad.add([l.number, "a color looks like this: #ffb000"])
        } else {
          c[i] = v
        }
      }
    }
    if (c != null) add_(name, scan, c)
  }
  static add_(name, scan, c) {
    Themes.set(name, scan, c)
    __themes.add(name)
  }

  // ---- settings ----
  static word(item, value) {                          // what is written in the file as the word for the command, or null
    if (item.id == "sound" && value == "off") return "mute"
    if (item.id == "resolution") return value == "auto" || value.contains("x") ? value : null
    if (item.words == null) return value == "" ? null : value
    if (item.isNumber) {
      var n = Num.fromString(value)
      return n == null || !n.isInteger || n < item.words.from || n > item.words.to ? null : value
    }
    if (item.id == "country" && value.count == 2) return value
    for (w in item.words) {
      if (Text.lower(w) == Text.lower(value)) return w
    }
    return null
  }
  static written(item, word) { item.id == "sound" && word == "mute" ? "off" : word }
  static setting_(l) {
    var item = Settings.named(l.section, Text.lower(l.name))
    if (item == null) {
      __bad.add([l.number, "[%(l.section)] has: " + Settings.inFile(l.section).map {|i| i.key }.join(", ")])
      return
    }
    var w = word(item, l.value)
    if (item.id == "theme" && !Sys.themes.any {|t| Text.lower(t) == Text.lower(w) }) w = null
    if (w == null) {
      var can = item.id == "theme" ? Sys.themes.join(", ") : (item.isNumber ? "%(item.words.from) to %(item.words.to)" : (item.words == null ? "1920x1080, for example" : item.words.map {|x| written(item, x) }.join(", ")))
      __bad.add([l.number, "%(item.key) can be: %(can)"])
      return
    }
    __mine[item.id] = [item, l, w]
    var now = item.value
    if (now[0] && now[1] != w) Setting.change(item.line(w))
  }
  // from here on, another value means that somebody changed it, not the file
  static settle() {
    for (id in __mine.keys) {
      var now = __mine[id][0].value
      if (!now[0]) {
        __still.add([__mine[id][1].number, "%(__mine[id][0].key): %(now[1])"])
        continue
      }
      __base[id] = now[1]
      if (now[1] != __mine[id][2]) __still.add([__mine[id][1].number, "%(__mine[id][0].key) is still %(written(__mine[id][0], now[1]))"])
    }
  }
  static sync() {
    if (__base.count == 0) return
    for (id in __base.keys.toList) {
      var now = __mine[id][0].value
      if (!now[0] || now[1] == __base[id]) continue
      __base[id] = now[1]
      change(__mine[id][1], written(__mine[id][0], now[1]))
    }
  }
  static change(l, value) {
    var text = File.read(path)
    if (text != __text) return                        // it is being changed by hand
    var lines = text.split("\n")
    var s = lines[l.number - 1]
    var eq = s.indexOf("=")
    var note = s.indexOf(" # ")
    lines[l.number - 1] = s[0..eq] + " " + value + (note > 0 ? s[note..-1] : (s.endsWith("\r") ? "\r" : ""))
    text = lines.join("\n")
    if (File.write(path, text)) __text = text
    __changes = File.changes(path)
    Sys.log("config: line %(l.number) is now %(value)")
  }

  static start() {
    __serial = 0
    __text = null
    __bad = []
    __still = []
    __base = {}
    __mine = {}
    __lines = []
    __themes = []
    __changes = File.changes(path)
    apply(Sys.booting)
    Timer.every(500) { tick() }
  }
  static tick() {
    if (File.changes(path) != __changes) {
      __changes = File.changes(path)
      apply(false)
    }
    if (__themes.count > 0 && !Sys.themes.contains(__themes[0])) themes_()      // themes.wren was saved
    __n = __n == null ? 0 : __n + 1
    if (__n % 4 == 0) sync()
  }

  // ---- the file as it comes, with everything that there is, as notes ----
  static template {
    var o = "# How sildenOS should be. Take the # away in front of a line, change it, and press Ctrl+S: it counts at once.\n" +
      "# The settings are those of the page SETTINGS. When you change one there, its line here changes too.\n" +
      "# config check  says whether everything is right,  config new  makes this file again.\n\n" +
      "# ---- keys: name = key, or several with a comma, or none ----\n[keys]\n"
    for (k in Keys.list(0)) o = o + "# " + Text.left("%(k[0]) = %(k[2])", 52) + " # %(k[1])\n"
    o = o + "\n# A key of your own: the key on the left, a command on the right\n# Start+X = matrix\n# Start+G = programs open NETWORK_TOOL\n# F9 = sildscope\n\n[editor keys]\n"
    for (k in Keys.list(1)) o = o + "# " + Text.left("%(k[0]) = %(k[2])", 52) + " # %(k[1])\n"
    o = o + "\n# ---- settings ----\n"
    for (section in Settings.words) {
      var items = Settings.inFile(section)
      if (items.count == 0) continue
      o = o + "[%(section)]\n"
      for (i in items) {
        var can = i.id == "theme" ? "F12 goes through them all" : (i.isNumber ? "%(i.words.from) to %(i.words.to)" : (i.words == null ? "" : i.words.map {|x| written(i, x) }.join(", ")))
        o = o + "# " + Text.left("%(i.key) = %(i.example)", 52) + (can == "" ? "" : " # %(can)") + "\n"
      }
      o = o + "\n"
    }
    o = o + "# ---- a theme of your own: [theme name], then  theme = name  under [appearance] ----\n# [theme mine]\n# based on = amber\n"
    var amber = Themes.get("amber")[0]
    for (i in 0...colors.count) o = o + "# %(colors[i][0]) = #" + hex(amber[i]) + "\n"
    return o + "# scan lines = 46\n\n# ---- commands that run when the PC has started, one on each line ----\n[start]\n# run = clock\n"
  }
  static hex(n) {
    var s = ""
    for (i in 0..5) {
      s = "0123456789abcdef"[n % 16] + s
      n = (n / 16).floor
    }
    return s
  }

  static check() {
    if (__bad.count == 0) Term.print(Color.ink(Color.ok) + "%(path): everything is right." + Color.ink(Color.text) + " %(__lines.count) lines count.")
    for (b in __bad) Term.print(Color.ink(Color.bad) + "line %(b[0])" + Color.ink(Color.text) + ": %(b[1])")
    for (b in __still) Term.print(Color.ink(Color.gw) + "line %(b[0])" + Color.ink(Color.text) + ": %(b[1])")
  }
  static list() {
    for (scope in 0..1) {
      Term.print(Color.ink(Color.sub) + (scope == 0 ? "EVERYWHERE" : "IN THE EDITOR") + Color.ink(Color.text))
      for (k in Keys.list(scope)) Term.print("  " + Text.left(k[0], 20) + Color.ink(k[2] == k[3] ? Color.text : Color.gw) + Text.left(k[2], 32) + Color.ink(Color.sub) + k[1] + Color.ink(Color.text))
    }
    Term.print("Other ones: " + Color.ink(Color.hi) + "config" + Color.ink(Color.text) + " opens the file.")
  }
}

Config.start()
Commands.add("config", "your own keys, settings and themes in one file: config [check | keys | new]") {|args|
  var w = args.count == 0 ? "" : args[0]
  if (w == "") {
    if (File.exists(Config.path) == 0) File.write(Config.path, Config.template)
    Sys.edit(Config.path)
  } else if (w == "check") {
    Config.check()
  } else if (w == "keys") {
    Config.list()
  } else if (w == "new") {
    var old = File.read(Config.path)
    if (old != null) File.write(Config.path + ".old", old)
    File.write(Config.path, Config.template)
    Term.print("%(Config.path) is new." + (old == null ? "" : " The one before is sildenOS.conf.old"))
  } else {
    Term.print("usage: config [check | keys | new]")
  }
}
