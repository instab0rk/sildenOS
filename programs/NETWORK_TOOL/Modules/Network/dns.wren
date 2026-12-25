// Names: questions to name servers, and what devices at home say about themselves (mDNS, NetBIOS, SSDP).
import "silden" for Net
import "Modules/Core/bytes" for Bytes, Ip

class Dns {
  static types { {"A": 1, "NS": 2, "CNAME": 5, "SOA": 6, "PTR": 12, "MX": 15, "TXT": 16, "AAAA": 28, "SRV": 33} }
  static typeName(n) {
    for (e in types) if (e.value == n) return e.key
    return "TYPE%(n)"
  }
  static reverse(ip) {
    var p = ip.split(".")
    return "%(p[3]).%(p[2]).%(p[1]).%(p[0]).in-addr.arpa"
  }
  static name_(name) {
    var s = ""
    for (part in name.split(".")) {
      var n = part.bytes.count
      if (n > 0 && n < 64) s = s + String.fromByte(n) + part
    }
    return s + "\0"
  }
  // questions: a list of [name, type]
  static ask(id, questions, multicast) {
    var s = Bytes.make([id >> 8, id & 255, multicast ? 0 : 1, 0, 0, questions.count, 0, 0, 0, 0, 0, 0])
    for (q in questions) s = s + name_(q[0]) + Bytes.make([0, q[1], multicast ? 128 : 0, 1])
    return s
  }
  // [name, where it ends]
  static nameAt(b, i) {
    var parts = []
    var end = null
    var hops = 0
    while (i < b.count && b[i] != 0 && hops < 40) {
      hops = hops + 1
      if (b[i] >= 192) {
        if (i + 1 >= b.count) break
        if (end == null) end = i + 2
        i = (b[i] & 63) * 256 + b[i + 1]
      } else {
        parts.add(Bytes.text(b, i + 1, b[i]))
        i = i + 1 + b[i]
      }
    }
    return [parts.join("."), end == null ? i + 1 : end]
  }
  // [error number, list of [name, type, value, ttl]]
  static read(s) {
    var b = s.bytes
    if (b.count < 12) return [-1, []]
    var i = 12
    for (k in 0...Bytes.u16(b, 4)) i = nameAt(b, i)[1] + 4
    var list = []
    var count = Bytes.u16(b, 6) + Bytes.u16(b, 8) + Bytes.u16(b, 10)
    for (k in 0...count) {
      if (i >= b.count) break
      var n = nameAt(b, i)
      i = n[1]
      if (i + 10 > b.count) break
      var type = Bytes.u16(b, i)
      var ttl = Bytes.u32(b, i + 4)
      var len = Bytes.u16(b, i + 8)
      i = i + 10
      if (i + len > b.count) break
      var v = null
      if (type == 1 && len == 4) {
        v = "%(b[i]).%(b[i + 1]).%(b[i + 2]).%(b[i + 3])"
      } else if (type == 2 || type == 5 || type == 12) {
        v = nameAt(b, i)[0]
      } else if (type == 15 && len > 2) {
        v = "%(Bytes.u16(b, i)) %(nameAt(b, i + 2)[0])"
      } else if (type == 33 && len > 6) {
        v = "%(nameAt(b, i + 6)[0]):%(Bytes.u16(b, i + 4))"
      } else if (type == 6) {
        v = nameAt(b, i)[0]
      } else if (type == 28 && len == 16) {
        v = (0...8).map {|k| hex(Bytes.u16(b, i + k * 2)) }.join(":")
      } else if (type == 16) {
        var t = []
        var j = i
        while (j < i + len) {
          t.add(Bytes.text(b, j + 1, b[j]))
          j = j + 1 + b[j]
        }
        v = t.join(" ")
      }
      if (v != null) list.add([n[0], type, v, ttl])
      i = i + len
    }
    return [b[3] & 15, list]
  }
  static hex(n) {
    var d = "0123456789abcdef"
    var s = ""
    while (n > 0) {
      s = d[n % 16] + s
      n = (n / 16).floor
    }
    return s == "" ? "0" : s
  }
}

// One question to one name server, asked again when nothing comes.
class Lookup {
  construct new(server, name, type) {
    _server = server
    _q = [name, type]
    _tries = 0
    send_()
  }
  send_() {
    _tries = _tries + 1
    _p = Net.udp(_server, 53, Dns.ask(Net.random, [_q], false), 1500)
  }
  done {
    if (_answers != null) return true
    if (!_p.done) return false
    if (!_p.ok || _p.answers.count == 0) {
      if (_p.what == "timeout" && _tries < 2) {
        send_()
        return false
      }
      _answers = []
      _error = _p.what
      return true
    }
    var r = Dns.read(_p.answers[0][1])
    _ms = _p.ms
    _answers = r[1]
    _error = {0: "", 2: "the server failed", 3: "no such name", 5: "refused"}[r[0]]
    if (_error == null) _error = "error %(r[0])"
    return true
  }
  answers { _answers }                               // [name, type, value, ttl]
  error { _error }
  ms { _ms }
  value {                                            // the first answer of the kind that was asked for
    for (a in _answers) if (a[1] == _q[1]) return a[2]
    return null
  }
}

// Asks one device for its name in every way there is.
class Namer {
  construct new(ip, dns) {
    _ip = ip
    _ptr = Lookup.new(dns, Dns.reverse(ip), 12)
    _local = Net.udp(ip, 5353, Dns.ask(0, [[Dns.reverse(ip), 12]], true), 1200)
    _nb = Net.udp(ip, 137, Bytes.make([1, 2, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 32]) + "CK" + "A" * 30 + Bytes.make([0, 0, 33, 0, 1]), 1200)
  }
  ip { _ip }
  done { _ptr.done && _local.done && _nb.done }
  name {
    if (_local.ok) for (a in Dns.read(_local.answers[0][1])[1]) if (a[1] == 12) return Namer.short(a[2])
    if (_nb.ok) {
      var b = _nb.answers[0][1].bytes
      if (b.count > 57) {
        for (i in 0...b[56]) {
          var at = 57 + i * 18
          if (at + 18 <= b.count && b[at + 15] == 0 && b[at + 16] < 128) return Bytes.text(b, at, 15).trim()
        }
      }
    }
    var v = _ptr.value
    return v == null ? null : Namer.short(v)
  }
  static short(s) {
    for (e in [".local", ".lan", ".home", ".localdomain", ".home.arpa", ".fritz.box"]) if (s.endsWith(e)) return s[0...s.bytes.count - e.bytes.count]
    return s
  }
}

// Asks everybody at once which services they offer.
class Services {
  static known { {
    "_googlecast._tcp": ["Chromecast", "tv"], "_airplay._tcp": ["AirPlay", "tv"], "_raop._tcp": ["AirPlay audio", "speaker"], "_companion-link._tcp": ["Apple device", "apple"],
    "_ipp._tcp": ["Printer", "printer"], "_ipps._tcp": ["Printer", "printer"], "_printer._tcp": ["Printer", "printer"], "_pdl-datastream._tcp": ["Printer", "printer"], "_uscan._tcp": ["Scanner", "printer"],
    "_spotify-connect._tcp": ["Spotify", "speaker"], "_sonos._tcp": ["Sonos", "speaker"], "_hap._tcp": ["HomeKit", "home"], "_hue._tcp": ["Philips Hue", "home"], "_matter._tcp": ["Matter", "home"], "_esphomelib._tcp": ["ESPHome", "home"], "_shelly._tcp": ["Shelly", "home"],
    "_androidtvremote2._tcp": ["Android TV", "tv"], "_amzn-wplay._tcp": ["Fire TV", "tv"], "_smb._tcp": ["Shared folders", ""], "_afpovertcp._tcp": ["Shared folders", "nas"], "_adisk._tcp": ["Time Machine", "nas"], "_ssh._tcp": ["SSH", ""], "_http._tcp": ["Web page", ""], "_workstation._tcp": ["Linux", "pc"]
  } }
  construct new() {
    var q = Services.known.keys.map {|k| [k + ".local", 12] }.toList
    _m = [Net.udp("224.0.0.251", 5353, Dns.ask(0, q[0...12], true), 3000), Net.udp("224.0.0.251", 5353, Dns.ask(0, q[12..-1], true), 3000)]
    _s = Net.udp("239.255.255.250", 1900, "M-SEARCH * HTTP/1.1\r\nHOST: 239.255.255.250:1900\r\nMAN: \"ssdp:discover\"\r\nMX: 2\r\nST: ssdp:all\r\n\r\n", 3500)
  }
  done { _m[0].done && _m[1].done && _s.done }
  // calls fn with address, service, kind, name (or null)
  each(fn) {
    var known = Services.known
    for (p in _m) for (a in p.answers) for (r in Dns.read(a[1])[1]) {
      if (r[1] == 12) {
        var type = r[0].endsWith(".local") ? r[0][0...-6] : r[0]
        var k = known[type]
        if (k != null) {
          var i = r[2].indexOf("._")
          var name = i > 0 ? r[2][0...i] : null
          if (name != null && name.contains("@")) name = name.split("@")[-1]
          fn.call(a[0], k[0], k[1], name)
        }
      }
    }
    for (a in _s.answers) {
      for (l in a[1].split("\r\n")) {
        var low = Services.lower(l)
        if (low.startsWith("st:") || low.startsWith("nt:")) {
          if (low.contains("internetgatewaydevice")) fn.call(a[0], "UPnP router", "router", null)
          if (low.contains("mediarenderer")) fn.call(a[0], "Media player", "tv", null)
          if (low.contains("mediaserver")) fn.call(a[0], "Media server", "nas", null)
          if (low.contains("zoneplayer")) fn.call(a[0], "Sonos", "speaker", null)
        }
      }
    }
  }
  static lower(s) {
    var o = ""
    for (c in s.codePoints) o = o + String.fromCodePoint(c >= 65 && c <= 90 ? c + 32 : c)
    return o
  }
}
