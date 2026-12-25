// Everything that is known about one device, as lines: beside the map and the list, or filling the page.
import "silden" for Screen, Color, Text
import "Modules/Core/draw" for Draw
import "Modules/Core/text" for Words
import "Modules/Network/identify" for Identify
import "Modules/Tools/ports" for Ports

class Card {
  // a list of [colour, text], [colour, text, value, its colour], [] (empty) and [null, times, 0 to 3] (a line of a graph)
  static lines(d, engine, w) {
    var l = []
    var head = Fn.new {|s|
      if (l.count > 0) l.add([])
      l.add([Color.hi, s])
    }
    var pair = Fn.new {|name, value, color|
      if (value != null && value != "") {
        var parts = Words.wrap(value, (w - 13).max(10))
        for (i in 0...parts.count) l.add([Color.sub, i == 0 ? name : "", parts[i], color])
      }
    }
    var say = Fn.new {|name, value| pair.call(name, value, Color.text) }
    var private = d.vendor == "private address"

    head.call("WHAT IT IS")
    pair.call("this is", d.what[1], Color.ok)
    say.call("because", d.what[2])
    say.call("kind", d.kind)
    say.call("model", d.fact("model"))
    say.call("made by", d.maker == "" ? "not known" : (private && d.maker == d.vendor ? "hidden, see hardware" : d.maker))
    if (d.vendor != "" && !private && d.maker != d.vendor && !Words.lower(d.maker).contains(Words.lower(d.vendor.split(" ")[0]))) say.call("network part", d.vendor)
    var s = Identify.system(d)
    if (s != null) say.call("system", s[0] + (s[1] == "" ? "" : " (%(s[1]))"))
    say.call("firmware", d.fact("firmware"))
    say.call("describes", d.fact("description") != "" ? d.fact("description") : d.fact("about"))
    say.call("its page", d.fact("title"))
    var q = engine.inquirer.about(d)
    if (q != null) pair.call("", "asking it now, %((q.progress * 100).floor)\% of the ports", Color.pc)

    head.call("ON THE NETWORK")
    say.call("address", d.ip)
    say.call("hardware", d.mac + (private ? " (made up by the device)" : ""))
    if (!d.own) {
      if (d.online) {
        pair.call("answers in", d.times.count == 0 ? "" : Draw.ms(d.ms) + (d.average == null ? "" : ", usually " + Draw.ms(d.average)) + (d.lost > 0 ? ", %(d.lost.round)\% lost" : ""), d.lost > 10 ? Color.gw : Color.text)
      } else {
        pair.call("answers in", engine.discovery.rounds == 0 ? "not known before a scan (R)" : "it is not here", Color.gw)
      }
    }
    var names = []
    for (n in [d.name, d.fact("host"), d.fact("mdns name"), d.fact("upnp name"), d.fact("netbios name"), d.fact("dns name"), d.fact("snmp name")]) if (n != "" && n != d.title && !names.contains(n)) names.add(n)
    say.call("also called", names.join(", "))
    say.call("workgroup", d.fact("workgroup"))
    say.call("offers", d.services.join(", "))
    say.call("web page", d.fact("page"))
    say.call("stands in", d.fact("place"))

    if (d.ports.count > 0) {
      head.call("OPEN PORTS")
      for (p in d.ports) {
        var bad = Ports.risky[p]
        pair.call(Text.right(p, 6), Ports.name(p) + (bad == null || bad[0] < 2 ? "" : ": " + bad[1]), bad == null ? Color.text : (bad[0] > 2 ? Color.bad : Color.gw))
      }
    }

    head.call("HISTORY")
    say.call("first seen", d.first)
    say.call("last seen", d.here && engine.again ? "now" : d.last)
    var t = engine.presence.today(d)
    if (t != null && t[0] + t[1] > 1) say.call("today", "here %((t[0] * 100 / (t[0] + t[1])).round)\% of the time" + (t[2] == 0 ? "" : ", gone %(t[2]) times"))

    head.call("YOURS")
    say.call("name", d.label)
    say.call("room", d.room)
    say.call("note", d.note)
    pair.call("approved", d.approved ? "yes" : "no: A says it is yours", d.approved ? Color.text : Color.gw)
    if (d.watched) say.call("watched", "yes, you are told when it comes and goes")
    if (d.times.where {|v| v != null }.count > 1) {
      l.add([])
      for (i in 0..3) l.add([null, d.times, i])
    }
    return l
  }
  static line_(e, x, y, w) {
    if (e.count == 4) {
      Screen.text(x, y, e[0], Text.left(e[1], 12))
      Screen.text(x + 13, y, e[3], e[2])
    } else if (e.count == 2) {
      Screen.text(x, y, e[0], e[1])
    } else if (e.count == 3) {
      var most = Draw.nice(e[1].reduce(0) {|a, b| b == null ? a : a.max(b) })
      if (e[2] == 0) {
        Screen.text(x, y, Color.sub, "answer time, top is %(most) ms")
      } else {
        Draw.graphLine(x, y, e[1].count.min(w), 3, e[2] - 1, e[1], most, Color.ok)
      }
    }
  }
  static all_(d, engine, w) {
    var l = Words.wrap(d.title, w).map {|t| [Color.hi, t] }.toList
    l.add([])
    l.addAll(lines(d, engine, w))
    return l
  }
  // one below the other, from line  top  on; gives the top that was possible
  static column(d, engine, r, top) {
    if (r.h < 1) return top
    var l = all_(d, engine, r.w)
    top = top.min(l.count - r.h).max(0)
    for (i in top...l.count.min(top + r.h)) line_(l[i], r.x, r.y + i - top, r.w)
    if (top + r.h < l.count) Screen.text(r.right - 6, r.bottom, Color.sub, " more ↓")
    return top
  }
  // fills the page: in columns side by side when it all fits like that, otherwise below each other to scroll
  static draw(d, engine, r, scroll) {
    var across = ((r.w + 3) / 60).floor.max(1)
    var cw = ((r.w + 3) / across).floor - 3
    if (across == 1) cw = r.w
    var l = all_(d, engine, cw)
    if (across > 1) {
      var at = []
      var c = 0
      var y = 0
      for (i in 0...l.count) {
        var e = l[i]
        // a heading goes with what comes after it, and a graph is not cut in two
        if (y >= r.h || (y > 0 && ((e.count == 2 && i > 1 && y + 2 >= r.h) || (e.count == 3 && e[2] == 0 && y + 4 > r.h)))) {
          c = c + 1
          y = 0
        }
        if (y > 0 || e.count > 0) {
          at.add([e, c, y])
          y = y + 1
        }
      }
      if (c < across) {
        for (a in at) line_(a[0], r.x + a[1] * (cw + 3), r.y + a[2], cw)
        return
      }
      cw = r.w
      l = all_(d, engine, cw)
    }
    scroll.each(r, l.count) {|i, y| line_(l[i], r.x, y, cw) }
  }
}
