// The tools page's tools. Each one gets what was typed and writes lines; tick() goes on until it says it is finished.
import "silden" for Net, Sys
import "Modules/Core/bytes" for Ip, Bytes
import "Modules/Core/draw" for Draw
import "Modules/Network/dns" for Dns, Lookup
import "Modules/Network/vendors" for Vendors
import "Modules/Tools/ports" for Ports

class Tool {
  // [name, what to type, example, tool]
  static all { [
    ["Port scan", "address, or address and ports (192.168.1.1 1-1024)", "", PortTool], ["Ping", "address or name", "1.1.1.1", PingTool], ["DNS lookup", "name, or name and type (example.com MX)", "example.com", DnsTool], ["Compare name servers", "name", "example.com", CompareTool],
    ["Web page check", "address", "https://example.com", WebTool], ["Time server", "address or name", "pool.ntp.org", TimeTool], ["Wake a device", "hardware address (AA:BB:CC:DD:EE:FF)", "", WakeTool], ["Who made it", "hardware address", "", VendorTool], ["Subnet calculator", "address/bits (192.168.1.0/24)", "", SubnetTool]
  ] }
}

class Base {
  construct new(text, out) {
    _words = text.split(" ").where {|w| w != "" }.toList
    _say = out
    _step = 0
  }
  words { _words }
  say(s) { _say.call(s) }
  step { _step }
  step=(v) { _step = v }
  // finds the address of a name first; ready is true when ip is there, failed when there is none
  resolve(name) {
    if (Ip.valid(name)) {
      _ip = name
    } else {
      _look = Lookup.new(Net.info.dns, name, 1)
    }
  }
  ip { _ip }
  ready {
    if (_ip == null && _look != null && _look.done) {
      _ip = _look.value
      if (_ip == null) {
        say("There is no address for that name: %(_look.error)")
        _failed = true
      } else {
        say("Its address is %(_ip)")
      }
      _look = null
    }
    return _ip != null
  }
  failed { _failed == true }
}

class PortTool is Base {
  construct new(text, out) {
    super(text, out)
    resolve(words[0])
    _ports = null
    if (words.count > 1) {
      _ports = []
      for (w in words.skip(1)) for (part in w.split(",")) {
        var r = part.split("-")
        var a = Num.fromString(r[0])
        var b = Num.fromString(r[-1])
        if (a != null && b != null && a > 0 && b < 65536) for (p in a..b) _ports.add(p)
      }
    }
  }
  tick() {
    if (failed) return true
    if (!ready) return false
    if (_scan == null) {
      _scan = _ports == null ? Ports.common(ip) : Ports.new(ip, _ports)
      _t = Sys.ticks
    }
    if (!_scan.done) return false
    for (p in _scan.open) say("  %(p)  open  %(Ports.name(p))" + (Ports.risky[p] == null ? "" : "   ! " + Ports.risky[p][1]))
    say("%(_scan.open.count) open, %(_scan.closed) closed, %(_scan.silent) without an answer, in %(((Sys.ticks - _t) / 100).round / 10) s")
    return true
  }
}

class PingTool is Base {
  construct new(text, out) {
    super(text, out)
    resolve(words[0])
    _n = 0
    _good = []
    _next = 0
  }
  tick() {
    if (failed) return true
    if (!ready) return false
    if (_p != null) {
      if (!_p.done) return false
      say(_p.ok ? "  %(ip)  %(Draw.ms(_p.ms))" : "  %(ip)  %(_p.what)")
      if (_p.ok) _good.add(_p.ms)
      _p = null
      _n = _n + 1
    }
    if (_n == 10) {
      if (_good.count > 0) say("%(_good.count) of 10 came back, on average after %(Draw.ms(_good.reduce {|a, b| a + b } / _good.count))")
      return true
    }
    if (Sys.ticks > _next) {
      _next = Sys.ticks + 500
      _p = Net.ping(ip, 1500)
    }
    return false
  }
}

class DnsTool is Base {
  construct new(text, out) {
    super(text, out)
    _types = words.count > 1 ? words.skip(1).toList : ["A", "AAAA", "MX", "NS", "TXT"]
    _ask = []
    var name = Ip.valid(words[0]) ? Dns.reverse(words[0]) : words[0]
    if (Ip.valid(words[0])) _types = ["PTR"]
    for (t in _types) {
      if (Dns.types[t] == null) {
        say("%(t) is not a kind this tool knows: %(Dns.types.keys.join(" "))")
      } else {
        _ask.add([t, Lookup.new(Net.info.dns, name, Dns.types[t])])
      }
    }
  }
  tick() {
    for (a in _ask) if (!a[1].done) return false
    for (a in _ask) {
      if (a[1].answers.count == 0) say("  %(a[0])  %(a[1].error == "" ? "nothing" : a[1].error)")
      for (r in a[1].answers) say("  %(Dns.typeName(r[1]))  %(r[2])   (%(r[3]) s)")
    }
    return true
  }
}

class CompareTool is Base {
  construct new(text, out) {
    super(text, out)
    _ask = []
    for (s in [["Yours", Net.info.dns], ["Cloudflare", "1.1.1.1"], ["Google", "8.8.8.8"], ["Quad9", "9.9.9.9"]]) _ask.add([s[0], s[1], Lookup.new(s[1], words[0], 1)])
  }
  tick() {
    for (a in _ask) if (!a[2].done) return false
    for (a in _ask) {
      var l = a[2].answers.where {|r| r[1] == 1 }.map {|r| r[2] }.toList
      say("  %(a[0]) (%(a[1]))  " + (a[2].ms == null ? "no answer" : Draw.ms(a[2].ms) + "  " + (l.count == 0 ? a[2].error : l.join(", "))))
    }
    return true
  }
}

class WebTool is Base {
  construct new(text, out) {
    super(text, out)
    var u = words[0].contains("://") ? words[0] : "https://" + words[0]
    say("Fetching %(u)")
    _f = Net.get(u)
  }
  tick() {
    if (!_f.done) return false
    if (_f.error != "") {
      say("  " + _f.error)
    } else {
      say("  status %(_f.status), %(_f.type)")
      say("  %(_f.bytes) bytes in %(_f.ms.round) ms")
      if (_f.url != words[0]) say("  ended at %(_f.url)")
      var i = _f.body.indexOf("<title")
      if (i >= 0) {
        var a = _f.body.indexOf(">", i)
        var b = _f.body.indexOf("</", i)
        if (a > 0 && b > a) say("  title: " + _f.body[a + 1...b].trim())
      }
    }
    return true
  }
}

class TimeTool is Base {
  construct new(text, out) {
    super(text, out)
    resolve(words[0])
  }
  tick() {
    if (failed) return true
    if (!ready) return false
    if (_p == null) _p = Net.udp(ip, 123, String.fromByte(35) + "\0" * 47, 2000)
    if (!_p.done) return false
    if (!_p.ok || _p.answers.count == 0 || _p.answers[0][1].bytes.count < 48) {
      say("  no time server there (%(_p.what))")
      return true
    }
    var b = _p.answers[0][1].bytes
    var s = Bytes.u32(b, 40) - 2208988800             // seconds since 1970, in universal time
    var day = s % 86400
    say("  it says %(two_((day / 3600).floor)):%(two_((day / 60).floor % 60)):%(two_(day % 60)) UTC, step %(b[1]) from an atomic clock, %(Draw.ms(_p.ms))")
    say("  the clock here says %(Sys.time.clock) local time")
    var t = Sys.time
    var off = (t.minute * 60 + t.second) - (s % 3600)
    if (off > 1800) off = off - 3600
    if (off < -1800) off = off + 3600
    say(off.abs <= 1 ? "  the clock here is right" : "  the clock here is %(off.abs) s %(off > 0 ? "ahead" : "behind")")
    return true
  }
  two_(n) { n < 10 ? "0%(n)" : "%(n)" }
}

class WakeTool is Base {
  construct new(text, out) {
    super(text, out)
    if (words[0].count == 17) {
      for (i in 0...3) Net.wake(words[0])
      say("  sent. It wakes if Wake-on-LAN is switched on in it, usually only with a cable.")
    } else {
      say("  a hardware address looks like AA:BB:CC:DD:EE:FF")
    }
  }
  tick() { true }
}

class VendorTool is Base {
  construct new(text, out) {
    super(text, out)
    var v = Vendors.find(upper_(words[0]))
    say("  " + (v == "" ? "not in the list" : v))
  }
  upper_(s) {
    var o = ""
    for (c in s.codePoints) o = o + String.fromCodePoint(c >= 97 && c <= 122 ? c - 32 : (c == 45 ? 58 : c))
    return o
  }
  tick() { true }
}

class SubnetTool is Base {
  construct new(text, out) {
    super(text, out)
    var p = words[0].split("/")
    var bits = p.count > 1 ? Num.fromString(p[1]) : 24
    if (!Ip.valid(p[0]) || bits == null || bits < 0 || bits > 32) {
      say("  write it like 192.168.1.0/24")
    } else {
      var size = 2.pow(32 - bits)
      var first = (Ip.num(p[0]) / size).floor * size
      say("  network    %(Ip.text(first))/%(bits)")
      say("  mask       %(Ip.text(4294967296 - size))")
      say("  first      %(Ip.text(bits > 30 ? first : first + 1))")
      say("  last       %(Ip.text(bits > 30 ? first + size - 1 : first + size - 2))")
      say("  broadcast  %(Ip.text(first + size - 1))")
      say("  devices    %(bits > 30 ? size : size - 2)")
    }
  }
  tick() { true }
}
