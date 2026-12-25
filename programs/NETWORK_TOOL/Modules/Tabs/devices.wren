// Everybody on the network, now and earlier, and all that is known about the chosen one.
import "silden" for Screen, Sys, Color, Text, Net, File
import "Modules/Core/bytes" for Ip
import "Modules/Core/draw" for Draw, Rows
import "Modules/Core/store" for Store
import "Modules/Core/text" for Words
import "Modules/Network/identify" for Identify
import "Modules/Tabs/card" for Card
import "Modules/Tools/ports" for Ports

class DevicesTab {
  construct new(window) {
    _w = window
    _rows = Rows.new()
    _find = ""
    _sort = 0
    _full = false
  }
  name { "DEVICES" }
  keys { _full ? "Esc the list   ↑↓ the next one   L name  G room  N note  K kind  A approve  M watch   I look closer  P ports  O its page  W wake" : "Enter all about it   F find  Z sort   L name  G room  N note  K kind  A approve  M watch   I look closer  P ports  O its page  W wake   E to a file   Del forget   R look again" }
  static sorts { ["address", "name", "kind", "maker", "answer time"] }
  list {
    var l = _w.engine.discovery.devices
    if (_find != "") l = l.where {|d| Words.lower([d.ip, d.mac, d.title, d.name, d.what[1], d.kind, d.maker, d.vendor, d.room, d.note, d.services.join(" ")].join(" ")).contains(_find) }.toList
    if (_sort == 0) return l
    l = l.map {|d| [_sort == 1 ? Words.lower(d.title) : (_sort == 2 ? d.kind : (_sort == 3 ? Words.lower(d.maker) : (d.ms == null ? 9999 : d.ms))), Ip.num(d.ip) || 0, d] }.toList
    l.sort {|a, b| a[0] == b[0] ? a[1] < b[1] : (_sort == 4 ? a[0] < b[0] : less_(a[0], b[0])) }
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
    _rows.at = list.indexOf(d).max(0)
  }
  chosen {
    var l = list
    return l.count == 0 ? null : l[_rows.at.min(l.count - 1)]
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
    var d = l.count == 0 ? null : l[_rows.at.min(l.count - 1).max(0)]
    if (_full && d != null) {
      _rows.fit(l.count, r.h)
      scanning_(d, r.x + 60.min(r.w - 30), r.y)
      Card.draw(d, _w.engine, r.x, r.y, r.w, r.h)
      return
    }
    var side = r.w > 110 ? 48 : 0
    var w = side > 0 ? r.w - side - 2 : r.w
    var rooms = l.any {|x| x.room != "" }
    // what is left goes to the name and to what it is
    var free = w - (w > 90 ? 46 : 28) - (rooms ? 11 : 0)
    var a = (free * 2 / 5).floor.max(12)
    var b = (free - a).max(0)
    Draw.head(r.x, r.y, w, "  " + Text.left("ADDRESS", 16) + Text.left("NAME", a) + " " + Text.left("WHAT IT IS", b) + (rooms ? " " + Text.left("ROOM", 10) : "") + (w > 90 ? " " + Text.left("MADE BY", 17) : "") + Text.right("TIME", 9))
    var h = (side > 0 ? r.h - 3 : (r.h / 2).floor - 2).max(4)
    _rows.fit(l.count, h)
    for (i in _rows.top...l.count.min(_rows.top + h)) {
      var x = l[i]
      var y = r.y + 1 + i - _rows.top
      var on = i == _rows.at
      if (on) Screen.fill(r.x, y, w - 1, 1, " ", Color.text, Color.node)
      var c = !x.online ? Color.sub : (x.router ? Color.gw : (x.own ? Color.pc : (x.named ? Color.ok : Color.text)))
      var c2 = x.online ? Color.text : Color.sub
      Screen.text(r.x, y, c, on ? Color.node : Color.back, (x.online ? "● " : "○ ") + Text.left(x.ip, 16) + Text.left(x.title, a) + " " + Color.ink(c2) + Text.left(x.what[1] == "not known" ? "-" : x.brief(b), b) + (rooms ? " " + Text.left(x.room, 10) : "") + (w > 90 ? " " + Text.left(x.maker, 17) : "") + Text.right(x.own ? "" : (x.online ? Draw.ms(x.ms) : "gone"), 9))
    }
    var all = _w.engine.discovery.devices
    var busy = _w.engine.inquirer.busy
    Draw.head(r.x, r.y + h + 2, w, (_find == "" ? "" : "%(l.count) with \"%(_find)\" (Esc shows all).  ") + "%(all.count {|x| x.online }) here now, %(all.count) known" + (_sort == 0 ? "" : ", sorted by " + DevicesTab.sorts[_sort]) + (busy > 0 ? ", asking %(busy) what they are" : ""))
    if (d == null) return
    if (side > 0) {
      scanning_(d, r.right - 22, r.y)
      Card.draw(d, _w.engine, r.right - side, r.y, side, r.h)
    } else {
      Card.draw(d, _w.engine, r.x, r.y + h + 4, r.w, r.h - h - 4)
    }
  }
  scanning_(d, x, y) {
    if (_scan == null || _scanned != d) return
    Screen.text(x, y, Color.sub, "ports ")
    Draw.meter(x + 6, y, 16, _scan.progress, Color.ok)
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
  ask_(label, text, fn) {
    _w.ask.start(label, text) {|s|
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
      var d = chosen
      _find = ""
      if (d != null) _rows.at = list.indexOf(d)
      return true
    }
    if (_rows.key(k)) return true
    if (k.name == "click") {
      var i = _rows.top + Sys.mouseY - Screen.view.y - 4
      if (!_full && i >= 0 && i < list.count) _rows.at = i
      return true
    }
    if (k.name == "doubleclick") {
      _full = !_full
      return true
    }
    if (k.char == "r") {
      _w.engine.discovery.now()
      return true
    }
    if (k.char == "f" || k.char == "/") {
      _w.ask.start("Find (address, name, kind, maker, room ...)", _find) {|s|
        _find = Words.lower(s)
        _rows.at = 0
      }
      return true
    }
    if (k.char == "z") {
      var d = chosen
      _sort = (_sort + 1) % DevicesTab.sorts.count
      if (d != null) _rows.at = list.indexOf(d).max(0)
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
      ask_("Which room is it in", d.room) {|s| d.fact("room", s) }
    } else if (k.char == "k") {
      ask_("What kind is it (%(Identify.kinds.join(" ")); empty: let the tool guess)", d.chosen) {|s|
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
    } else if (k.name == "delete") {
      _w.engine.discovery.forget(d)
      _full = false
    } else {
      return false
    }
    return true
  }
}
