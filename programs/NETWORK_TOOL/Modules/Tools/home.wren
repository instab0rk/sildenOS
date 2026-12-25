// Tools for the network at home: nothing here goes further than the router.
import "silden" for Net, Sys, Text, File
import "Modules/Core/bytes" for Ip
import "Modules/Core/draw" for Draw
import "Modules/Core/store" for Store
import "Modules/Network/monitor" for Monitor
import "Modules/Network/snmp" for Snmp, SnmpColumn
import "Modules/Network/upnp" for Igd
import "Modules/Tools/base" for Base

class Pair {
  static line(name, value) { "  " + Text.left(name, 15) + value }
  static size(b) { b >= 1073741824 ? "%((b / 107374182.4).round / 10) GB" : "%((b / 1048576).round) MB" }
}

// What the router tells about itself, the line and the ports it has opened, without a password (UPnP).
class RouterTool is Base {
  construct new(text, out) {
    super(text, out)
    var r = Base.engine.discovery.router
    if (r == null) {
      say("  the router has not been found yet")
      return
    }
    _r = r
    say(Pair.line("address", "%(r.ip)  %(r.mac)"))
    for (k in [["made by", r.maker], ["model", r.fact("model")], ["firmware", r.fact("firmware")], ["its page", r.fact("page")]]) if (k[1] != "") say(Pair.line(k[0], k[1]))
    if (r.location == "") {
      say("  It does not tell more: UPnP is off in it, which is also the safest.")
    } else {
      _igd = Igd.new(r.location)
    }
  }
  tick() {
    if (_igd == null) return true
    if (!_igd.done) return false
    var g = _igd
    if (g.error != "") say("  " + g.error)
    var n = Fn.new {|k| Num.fromString(g.value(k)) || 0 }
    var ip = g.value("NewExternalIPAddress")
    if (ip != "") {
      var pub = Base.engine.public
      say(Pair.line("internet side", ip + (Ip.private(ip) || Ip.shared(ip) ? "  private: there is another router, or the operator's (CGNAT), in front of it" : (pub != null && pub[0] != ip ? "  but we are seen as %(pub[0]): two routers, or a VPN" : ""))))
    }
    if (g.value("NewConnectionStatus") != "") say(Pair.line("connection", g.value("NewConnectionStatus") + (g.value("NewUptime") == "" ? "" : ", for %(Monitor.time(n.call("NewUptime")))")))
    if (n.call("NewLayer1DownstreamMaxBitRate") > 0) say(Pair.line("line", "%(g.value("NewWANAccessType"))  %(Draw.speed(n.call("NewLayer1DownstreamMaxBitRate"))) down, %(Draw.speed(n.call("NewLayer1UpstreamMaxBitRate"))) up"))
    if (g.value("NewTotalBytesReceived") != "") say(Pair.line("traffic", "%(Pair.size(n.call("NewTotalBytesReceived"))) in, %(Pair.size(n.call("NewTotalBytesSent"))) out (many routers start again at 4 GB)"))
    if (g.found) {
      say(g.maps.count == 0 ? "  It has opened no ports for the internet." : "Ports it has opened for the internet:")
      for (m in g.maps) {
        var d = Base.engine.discovery.byIp(m[2])
        say("  %(m[0]) %(Text.right(m[1], 5))  to  %(m[2]):%(m[3])  %(d == null ? "" : d.title)  %(m[4])")
      }
    }
    return true
  }
}

class SnmpTool is Base {
  construct new(text, out) {
    super(text, out)
    resolve(words[0])
    _step = -1
  }
  tick() {
    if (failed) return true
    if (!ready) return false
    if (_p == null) {
      _p = Net.udp(ip, 161, Snmp.ask(Snmp.about, false), 2500)
      // tables: [heading, columns, most rows, how to write a row]
      _tables = [
        ["What is left in the printer:", ["1.3.6.1.2.1.43.11.1.1.6", "1.3.6.1.2.1.43.11.1.1.8", "1.3.6.1.2.1.43.11.1.1.9"], 16, Fn.new {|r|
          var left = r[2]
          return "  " + Text.left(r[0], 40) + (left == -3 ? "some" : (!(left is Num) || left < 0 || !(r[1] is Num) || r[1] <= 0 ? "not known" : "%((left * 100 / r[1]).round)\%" + (left * 10 <= r[1] ? "   get a new one" : "")))
        }],
        ["Disks and memory:", ["1.3.6.1.2.1.25.2.3.1.3", "1.3.6.1.2.1.25.2.3.1.4", "1.3.6.1.2.1.25.2.3.1.5", "1.3.6.1.2.1.25.2.3.1.6"], 24, Fn.new {|r|
          if (!(r[1] is Num) || !(r[2] is Num) || !(r[3] is Num) || r[2] <= 0) return null
          return "  " + Text.left(r[0], 40) + "%(Pair.size(r[1] * r[3])) of %(Pair.size(r[1] * r[2])) used, %((r[3] * 100 / r[2]).round)\%" + (r[3] > r[2] * 0.9 ? "   almost full" : "")
        }],
        ["Network ports:", ["1.3.6.1.2.1.2.2.1.2", "1.3.6.1.2.1.2.2.1.8", "1.3.6.1.2.1.2.2.1.5", "1.3.6.1.2.1.2.2.1.10", "1.3.6.1.2.1.2.2.1.16"], 52, Fn.new {|r|
          return "  " + Text.left(r[0], 34) + Text.left(r[1] == 1 ? "up" : "down", 6) + Text.right(r[1] == 1 && r[2] is Num && r[2] > 0 ? Draw.speed(r[2]) : "", 11) + "   " + (r[3] is Num && r[4] is Num ? "%(Pair.size(r[3])) in, %(Pair.size(r[4])) out" : "")
        }]
      ]
    }
    if (!_p.done) return false
    if (_step < 0) {
      var r = _p.ok && _p.answers.count > 0 ? Snmp.read(_p.answers[0][1]) : []
      if (r.count < 5) {
        say("  no answer: SNMP is off in it, which is common and fine")
        return true
      }
      for (k in [["is", r[0][2]], ["name", r[3][2]], ["place", r[4][2]], ["looked after", r[2][2]], ["running for", r[1][2] is Num ? Monitor.time((r[1][2] / 100).floor) : ""]]) if (k[1] is String && k[1] != "") say(Pair.line(k[0], k[1]))
      _step = 0
    }
    if (_step == _tables.count) {
      say("  If you do not use SNMP, switch it off in the device: it answers anybody at home.")
      return true
    }
    var t = _tables[_step]
    if (_cols == null) _cols = [SnmpColumn.new(ip, t[1][0], t[2])]
    if (!_cols[-1].done) return false
    if (_cols[0].rows.count > 0 && _cols.count < t[1].count) {
      _cols.add(SnmpColumn.new(ip, t[1][_cols.count], t[2]))
      return false
    }
    if (_cols[0].rows.count > 0) {
      say(t[0])
      for (k in _cols[0].rows.keys) {
        var l = t[3].call(_cols.map {|c| c.rows[k] }.toList)
        if (l != null) say(l)
      }
    }
    _cols = null
    _step = _step + 1
    return false
  }
}

// Which addresses are taken, and by whom.
class PlanTool is Base {
  construct new(text, out) {
    super(text, out)
    var info = Net.info
    if (!info.online) {
      say("  not connected")
      return
    }
    var used = {}
    for (d in Base.engine.discovery.devices) if (d.ip != "" && (used[d.ip] == null || d.online)) used[d.ip] = d
    var hosts = Ip.hosts(info)
    var free = 0
    var line = ""
    var at = 0
    say("  %(hosts[0]) to %(hosts[-1]).   █ here now   ▒ was here before   · free")
    for (h in hosts) {
      var d = used[h]
      if (d == null) free = free + 1
      if (at % 32 == 0) line = "  " + Text.left(h, 17)
      line = line + (d == null ? "·" : (d.online ? "█" : "▒"))
      at = at + 1
      if (at % 32 == 0 || at == hosts.count) say(line)
    }
    // the longest piece nobody has used, for addresses you give out yourself
    var best = [0, 0]
    var from = 0
    for (i in 0..hosts.count) {
      if (i == hosts.count || used[hosts[i]] != null) {
        if (i - from > best[1]) best = [from, i - from]
        from = i + 1
      }
    }
    say("  %(free) of %(hosts.count) have never been used here" + (best[1] == 0 ? "" : ", most of them together: %(hosts[best[0]]) to %(hosts[best[0] + best[1] - 1])"))
    say("  For a fixed address, reserve one in the router: then it is not given to anybody else.")
  }
  tick() { true }
}

class UptimeTool is Base {
  construct new(text, out) {
    super(text, out)
    var p = Base.engine.presence
    var board = p.board(7)
    var l = []
    for (d in Base.engine.discovery.devices) {
      var s = board[d.mac]
      if (s != null && s[0] + s[1] >= 6) l.add([s[0] * 100 / (s[0] + s[1]), s, d])
    }
    l.sort {|a, b| a[0] < b[0] }
    if (l.count == 0) {
      say("  too little is known yet: it is noted every five minutes while NETWORK_TOOL runs")
      return
    }
    say("The last 7 days, as long as NETWORK_TOOL was running. The least first:")
    say("  " + Text.left("DEVICE", 30) + Text.right("HERE", 6) + "  " + Text.left("", 21) + Text.right("GONE", 6) + "  LONGEST")
    for (e in l) say("  " + Text.left(e[2].title, 30) + Text.right("%(e[0].round)\%", 6) + "  " + Text.left("█" * (e[0] / 5).round, 21) + Text.right("%(e[1][2])", 6) + "  " + (e[1][3] == 0 ? "" : Monitor.time(e[1][3] * 300)) + (e[1][2] > 20 ? "   comes and goes a lot" : ""))
    say("  Phones and PCs come and go. A camera, plug or printer that does has bad Wi-Fi or bad power.")
  }
  tick() { true }
}

class NetworksTool is Base {
  construct new(text, out) {
    super(text, out)
    var l = File.list(Store.folder + "/Networks")
    if (l != null) for (e in l) if (e.isDir) {
      var t = File.read(Store.folder + "/Networks/" + e.name + "/devices.txt")
      var rows = t == null ? [] : t.split("\n").where {|x| x != "" }.map {|x| x.split("\t") }.where {|x| x.count > 6 }.toList
      say("  " + Text.left(e.name, 32) + Text.left("%(rows.count) devices", 14) + (e.name == Store.network ? "we are here" : (rows.count == 0 ? "" : "last here " + rows.map {|x| x[6] }.reduce {|a, b| later_(a, b) ? a : b })))
    }
  }
  later_(a, b) { (Num.fromString(a.replace("-", "").replace(":", "").replace(" ", "")) || 0) > (Num.fromString(b.replace("-", "").replace(":", "").replace(" ", "")) || 0) }
  tick() { true }
}
