// Everybody on the network, now and earlier, and all that is known about the chosen one.
import "silden" for Screen, Sys, Color, Text, Net, File, Rect
import "Modules/Core/bytes" for Ip
import "Modules/Core/draw" for Draw, Rows, Scroll
import "Modules/Core/store" for Store
import "Modules/Core/text" for Order, Words
import "Modules/Network/identify" for Identify
import "Modules/Tabs/card" for Card
import "Modules/Tools/ports" for Ports

class DevicesTab {
  construct new(window) {
    _w = window
    _rows = Rows.new()
    _scroll = Scroll.new()
    _find = ""
    _sort = 0
    _full = false
  }
  name { "DEVICES" }
  keys { _full ? "Esc the list   ↑↓ the next one   PgUp PgDn scroll   L name   G room   N note   K kind   A approve   M watch   I look closer   P ports   O its page   W wake" : "Enter all about it   F find   Z sort   L name   G room   N note   K kind   A approve   M watch   I look closer   P ports   O its page   W wake   E to a file   Del forget" }
  static sorts { ["address", "name", "kind", "maker", "answer time"] }
  list {
    var l = _w.engine.discovery.devices
    if (_find != "") l = l.where {|d| Words.lower([d.ip, d.mac, d.title, d.name, d.what[1], d.kind, d.maker, d.vendor, d.room, d.note, d.services.join(" ")].join(" ")).contains(_find) }.toList
    if (_sort == 0) return l
    l = l.map {|d| [_sort == 1 ? Words.lower(d.title) : (_sort == 2 ? d.kind : (_sort == 3 ? Words.lower(d.maker) : (d.ms == null ? 9999 : d.ms))), Ip.num(d.ip) || 0, d] }.toList
    l = Order.by(l) {|a, b| a[0] == b[0] ? a[1] < b[1] : (_sort == 4 ? a[0] < b[0] : less_(a[0], b[0])) }
    return l.map {|e| e[2] }.toList
  }
  less_(a, b) {                                      // nothing comes last
    if (a == "" || b == "") return a != ""
    var x = a.bytes
    var y = b.bytes
    for (i in 0...x.count.min(y.count)) if (x[i] != y[i]) return x[i] < y[i]
    return x.count < y.count
  }
  show(d) {
    _find = ""
    _full = true
    _scroll.top = 0
    _w.device = d
  }
  chosen {
    var l = list
    return l.count == 0 ? null : (l.contains(_w.device) ? _w.device : l[_rows.at.min(l.count - 1)])
  }
  tick() {
    if (_scan != null && _scan.done) {
      if (_scanned != null) _scanned.ports = _scan.open
      _w.engine.discovery.save()
      _scan = null
    }
  }
  draw(r) {
    var l = list
    var d = chosen
    _rows.at = d == null ? 0 : l.indexOf(d)
    if (d != null) _w.device = d
    if (_full && d != null) {
      var h = scanning_(d, r.x, r.y) ? 2 : 0
      Card.draw(d, _w.engine, Rect.new(r.x, r.y + h, r.w - 1, r.h - h), _scroll)
      return
    }
    var again = _w.engine.discovery.rounds > 0
    var w = r.w - 1
    var rooms = l.any {|x| x.room != "" }
    // what is left goes to the name and to what it is; long ones go on below
    var free = w - (w > 90 ? 46 : 29) - (rooms ? 11 : 0)
    var a = (free * 2 / 5).floor.max(12)
    var b = (free - a).max(12)
    var widths = [2, 16, a, 1, b, 1]
    if (rooms) widths.addAll([10, 1])
    if (w > 90) widths.addAll([16, 1])
    widths.add(-9)
    var none = [Color.sub, ""]
    var heads = ["", "ADDRESS", "NAME", "", "WHAT IT IS", ""]
    if (rooms) heads.addAll(["ROOM", ""])
    if (w > 90) heads.addAll(["MADE BY", ""])
    heads.add("TIME")
    Screen.text(r.x, r.y, Color.sub, Draw.row(heads.map {|t| [Color.sub, t] }.toList, widths)[0])
    var rows = l.map {|x|
      var c = !x.online ? Color.sub : (x.router ? Color.gw : (x.own ? Color.pc : (x.named ? Color.ok : Color.text)))
      var c2 = x.online ? Color.text : Color.sub
      var cells = [[c, x.online ? "●" : "○"], [c, x.ip], [c, x.title], none, [c2, x.what[1] == "not known" ? "-" : x.what[1]], none]
      if (rooms) cells.addAll([[c2, x.room], none])
      if (w > 90) cells.addAll([[c2, x.maker], none])
      cells.add([c2, x.own ? "" : (x.online ? Draw.ms(x.ms) : (again ? "gone" : "-"))])
      return Draw.row(cells, widths)
    }.toList
    var all = _w.engine.discovery.devices
    var busy = _w.engine.inquirer.busy
    var foot = []
    if (_find != "") foot.add([Color.hi, "%(l.count) with \"%(_find)\" (Esc shows all).  "])
    foot.add([Color.sub, all.count == 0 ? "Nobody is known here yet. R looks for them." : (again ? "%(all.count {|x| x.online }) here at the last scan, %(all.count) known" : "%(all.count) known from before. R looks who is here now")])
    if (_sort != 0) foot.add([Color.sub, ", sorted by " + DevicesTab.sorts[_sort]])
    if (busy > 0) foot.add([Color.sub, ", asking %(busy) what they are"])
    if (_scan != null) foot.add([Color.sub, "   ports of %(_scanned.ip): %((_scan.progress * 100).floor)\%"])
    var place = Draw.place(foot, w)
    var fh = place[-1][1] + 1
    // without the panel at the right, the lower half tells about the chosen one
    var h = _w.panel != null ? r.h - 2 - fh : ((r.h - 3 - fh) / 2).floor
    _rows.draw(Rect.new(r.x, r.y + 1, w, h), rows)
    for (p in place) Screen.text(r.x + p[0], r.y + h + 2 + p[1], p[2], p[3])
    if (_w.panel == null && d != null) {
      var y = h + 3 + fh
      Card.column(d, _w.engine, Rect.new(r.x, r.y + y, w, r.h - y), 0)
    }
  }
  scanning_(d, x, y) {
    if (_scan == null || _scanned != d) return false
    Screen.text(x, y, Color.sub, "ports " + Draw.bar(16, _scan.progress, Color.ok))
    return true
  }
  // all of it as a table for a spreadsheet
  export_() {
    var q = Fn.new {|s|
      s = "%(s)".replace("\"", "\"\"")
      if (s != "" && "=+-@".contains(s[0])) s = "'" + s  // names come from the network: a spreadsheet must not take them for formulas
      return "\"" + s + "\""
    }
    var t = ["here,address,hardware,name,your name,what,kind,model,maker,system,room,note,offers,open ports,first seen,last seen,approved"]
    for (d in _w.engine.discovery.devices) {
      var s = Identify.system(d)
      t.add([d.online ? "yes" : "no", d.ip, d.mac, d.name, d.label, d.what[1], d.kind, d.fact("model"), d.maker, s == null ? "" : s[0], d.room, d.note, d.services.join(", "), d.ports.join(" "), d.first, d.last, d.approved ? "yes" : "no"].map {|c| q.call(c) }.join(","))
    }
    var f = "/home/documents/devices-%(Sys.time.date).csv"
    File.makeDir("/home/documents")
    if (File.write(f, t.join("\r\n") + "\r\n")) {
      Sys.status(Color.ok, "All %(t.count - 1) devices are in %(f)")
    } else {
      Sys.status(Color.bad, "Could not write %(f)")
    }
  }
  ask_(label, text, fn) { ask_(label, text, [], fn) }
  ask_(label, text, words, fn) {
    _w.ask.start(label, text, words) {|s|
      fn.call(s)
      _w.engine.discovery.save()
    }
  }
  key(k) {
    if (_full && k.name == "escape") {
      _full = false
      return true
    }
    if (_find != "" && k.name == "escape") {
      _find = ""
      return true
    }
    if (_full && ["pageup", "pagedown", "home", "end", "wheelup", "wheeldown"].contains(k.name)) return _scroll.key(k)
    if (_full && (k.name == "up" || k.name == "down")) {
      var l = list
      if (l.count > 0) _w.device = l[(l.indexOf(chosen) + (k.name == "up" ? -1 : 1)).max(0).min(l.count - 1)]
      _scroll.top = 0
      return true
    }
    if (!_full && _rows.key(k)) {
      var l = list
      if (l.count > 0) _w.device = l[_rows.at.min(l.count - 1)]
      return true
    }
    if (k.name == "doubleclick") {
      _full = !_full
      _scroll.top = 0
      return true
    }
    if (k.char == "f" || k.char == "/") {
      _w.ask.start("Find (address, name, kind, maker, room ...)", _find) {|s|
        _find = Words.lower(s)
      }
      return true
    }
    if (k.char == "z") {
      _sort = (_sort + 1) % DevicesTab.sorts.count
      return true
    }
    if (k.char == "e") {
      export_()
      return true
    }
    var d = chosen
    if (d == null) return false
    if (k.char == "l") {
      ask_("What is it called", d.label) {|s| d.label = s }
    } else if (k.char == "n") {
      ask_("Note", d.note) {|s| d.note = s }
    } else if (k.char == "g") {
      ask_("Which room is it in", d.room, _w.engine.discovery.devices.map {|x| x.room }.where {|x| x != "" }.toList) {|s| d.fact("room", s) }
    } else if (k.char == "k") {
      ask_("What kind is it (%(Identify.kinds.join(" ")); empty: let the tool guess)", d.chosen, Identify.kinds) {|s|
        s = Words.lower(s)
        if (s == "" || Identify.kinds.contains(s)) {
          d.fact("kind", s)
        } else {
          Sys.status(Color.bad, "There is no kind called %(s)")
        }
      }
    } else if (k.char == "a") {
      d.fact("approved", d.fact("approved") == "" ? "yes" : "")
      _w.engine.discovery.save()
    } else if (k.char == "m") {
      d.fact("watch", d.watched ? "" : "yes")
      _w.engine.discovery.save()
      Sys.status(Color.text, d.watched ? "You are told when %(d.title) comes and goes" : "%(d.title) is not watched any more")
    } else if (k.char == "p") {
      if (_scan != null) _scan.stop()
      _scanned = d
      _scan = Ports.common(d.ip)
    } else if (k.char == "i") {
      if (d.online && !d.own) _w.engine.inquirer.ask(d)
    } else if (k.char == "o") {
      if (d.fact("page") == "") {
        Sys.status(Color.text, "%(d.title) has no web page that is known. I looks for one")
      } else {
        Sys.run("web \"%(d.fact("page").replace("\"", ""))\"")
      }
    } else if (k.char == "w") {
      for (i in 0...3) Net.wake(d.mac)
      Sys.status(Color.ok, "Sent a wake-up call to %(d.title)")
    } else if (k.name == "enter") {
      _full = !_full
      _scroll.top = 0
    } else if (k.name == "delete") {
      _w.engine.discovery.forget(d)
      _full = false
    } else {
      return false
    }
    return true
  }
}
