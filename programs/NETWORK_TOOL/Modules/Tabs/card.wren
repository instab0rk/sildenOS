// Everything that is known about one device, as lines: beside the map and the list, or filling the page.
import "silden" for Screen, Color, Text
import "Modules/Core/draw" for Draw
import "Modules/Core/text" for Words
import "Modules/Network/identify" for Identify
import "Modules/Tools/ports" for Ports

class Card {
  // a list of [colour, text], [colour, text, value, its colour], [] (empty) and [null, times] (a graph, 4 lines)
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
        pair.call("answers in", "it is not here", Color.gw)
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
    say.call("last seen", d.online ? "now" : d.last)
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
      l.add([null, d.times])
      for (i in 0..2) l.add([])
    }
    return l
  }
  // draws them in columns side by side; how many lines there was no room for
  static draw(d, engine, x, y, w, h) {
    Screen.text(x, y, Color.hi, Text.cut(d.title, w))
    var across = ((w + 3) / 60).floor.max(1)
    var cw = ((w + 3) / across).floor - 3
    var l = lines(d, engine, cw)
    var top = y + 2
    var room = h - 2
    var i = 0
    for (c in 0...across) {
      var cx = x + c * (cw + 3)
      var ry = top
      while (i < l.count && l[i].count == 0 && ry == top) i = i + 1
      while (i < l.count && ry < top + room) {
        var e = l[i]
        // a heading goes with what comes after it, and a graph is not cut in two
        if (c + 1 < across && ry > top && ((e.count == 2 && e[0] != null && ry + 2 >= top + room) || (e.count == 2 && e[0] == null && ry + 4 > top + room))) break
        if (e.count == 4) {
          Screen.text(cx, ry, e[0], Text.left(e[1], 12))
          Screen.text(cx + 13, ry, e[3], Text.cut(e[2], cw - 13))
        } else if (e.count == 2 && e[0] != null) {
          Screen.text(cx, ry, e[0], Text.cut(e[1], cw))
        } else if (e.count == 2 && ry + 4 <= top + room) {
          var most = Draw.nice(e[1].reduce(0) {|a, b| b == null ? a : a.max(b) })
          Screen.text(cx, ry, Color.sub, "answer time, top is %(most) ms")
          Draw.graph(cx, ry + 1, e[1].count.min(cw), 3, e[1], most, Color.ok)
        }
        i = i + 1
        ry = ry + 1
      }
    }
    return l.count - i
  }
}
