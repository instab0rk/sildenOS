// Names: questions to name servers, and what devices at home say about themselves (mDNS, NetBIOS, SSDP).
import "silden" for Net
import "Modules/Core/bytes" for Bytes
import "Modules/Core/text" for Words, Url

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
  // [error number, list of [name, type, value, ttl]]; a TXT record has its pieces as a list after those four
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
      var t = null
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
        t = []
        var j = i
        while (j < i + len) {
          t.add(Bytes.text(b, j + 1, b[j]))
          j = j + 1 + b[j]
        }
        v = t.join(" ")
      }
      if (v != null) list.add(t == null ? [n[0], type, v, ttl] : [n[0], type, v, ttl, t])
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
    for (k in ["mdns name", "netbios name", "dns name"]) if (names[k] != null) return names[k]
    return null
  }
  // everything it is called, and its workgroup: "mdns name", "netbios name", "workgroup", "dns name"
  names {
    if (_names != null) return _names
    _names = {}
    if (_local.ok) for (a in Dns.read(_local.answers[0][1])[1]) if (a[1] == 12) _names["mdns name"] = Namer.short(a[2])
    if (_nb.ok) {
      var b = _nb.answers[0][1].bytes
      if (b.count > 57) {
        for (i in 0...b[56]) {
          var at = 57 + i * 18
          if (at + 18 <= b.count && b[at + 15] == 0) {
            var k = b[at + 16] < 128 ? "netbios name" : "workgroup"
            if (_names[k] == null) _names[k] = Words.clean(Bytes.text(b, at, 15), 15)
          }
        }
      }
    }
    if (_ptr.value != null) _names["dns name"] = Namer.short(_ptr.value)
    return _names
  }
  static short(s) {
    for (e in [".local", ".lan", ".home", ".localdomain", ".home.arpa", ".fritz.box"]) if (s.endsWith(e)) return s[0...s.bytes.count - e.bytes.count]
    return s
  }
}

// Asks everybody at once which services they offer.
class Services {
  // kind of service: [its name here, what a device that has it is, how sure that is (1 most)]
  static known { {
    "_sonos._tcp": ["Sonos", "speaker", 1], "_ipp._tcp": ["Printer", "printer", 1], "_ipps._tcp": ["Printer", "printer", 1], "_printer._tcp": ["Printer", "printer", 1], "_pdl-datastream._tcp": ["Printer", "printer", 1], "_uscan._tcp": ["Scanner", "printer", 2], "_scanner._tcp": ["Scanner", "printer", 2],
    "_hue._tcp": ["Philips Hue", "light", 1], "_elg._tcp": ["Elgato light", "light", 1], "_shelly._tcp": ["Shelly", "home", 1], "_esphomelib._tcp": ["ESPHome", "home", 1], "_home-assistant._tcp": ["Home Assistant", "server", 1], "_nvstream._tcp": ["Game streaming", "pc", 2],
    "_googlecast._tcp": ["Chromecast", "tv", 3], "_androidtvremote2._tcp": ["Android TV", "tv", 2], "_amzn-wplay._tcp": ["Fire TV", "tv", 2], "_touch-able._tcp": ["Apple TV remote", "tv", 3], "_mediaremotetv._tcp": ["Apple TV remote", "tv", 3], "_airplay._tcp": ["AirPlay", "tv", 5], "_raop._tcp": ["AirPlay audio", "speaker", 6], "_spotify-connect._tcp": ["Spotify", "speaker", 7],
    "_adisk._tcp": ["Time Machine", "nas", 4], "_afpovertcp._tcp": ["Shared folders", "nas", 5], "_plexmediasvr._tcp": ["Plex", "server", 6], "_hap._tcp": ["HomeKit", "home", 6], "_homekit._tcp": ["HomeKit", "home", 6], "_matter._tcp": ["Matter", "home", 6], "_matterc._udp": ["Matter", "home", 6], "_meshcop._udp": ["Thread", "home", 8],
    "_companion-link._tcp": ["Apple device", "apple", 9], "_apple-mobdev2._tcp": ["iPhone or iPad", "phone", 3], "_rdlink._tcp": ["Apple device", "apple", 9], "_sleep-proxy._udp": ["Apple sleep proxy", "apple", 9], "_workstation._tcp": ["Linux", "pc", 8],
    "_smb._tcp": ["Shared folders", "", 9], "_ssh._tcp": ["SSH", "", 9], "_sftp-ssh._tcp": ["SSH files", "", 9], "_http._tcp": ["Web page", "", 9], "_https._tcp": ["Web page", "", 9], "_device-info._tcp": ["", "", 9], "_daap._tcp": ["Music sharing", "", 9], "_mqtt._tcp": ["MQTT", "home", 8]
  } }
  construct new() {
    __known = Services.known
    var q = ["_services._dns-sd._udp"]
    q.addAll(__known.keys)
    q = q.map {|k| [k + ".local", 12] }.toList
    _m = []
    var i = 0
    while (i < q.count) {
      _m.add(Net.udp("224.0.0.251", 5353, Dns.ask(0, q[i...(i + 12).min(q.count)], true), 3000))
      i = i + 12
    }
    _s = Net.udp("239.255.255.250", 1900, "M-SEARCH * HTTP/1.1\r\nHOST: 239.255.255.250:1900\r\nMAN: \"ssdp:discover\"\r\nMX: 2\r\nST: ssdp:all\r\n\r\n", 3500)
  }
  done { _m.all {|p| p.done } && _s.done }
  // "_ipp._tcp" of "Some printer._ipp._tcp.local", "" when there is none
  static type_(s) {
    var p = s.split(".")
    for (i in 0...p.count) if (p[i].startsWith("_") && i + 1 < p.count && (p[i + 1] == "_tcp" || p[i + 1] == "_udp")) return p[i] + "." + p[i + 1]
    return ""
  }
  // calls fn with address, service, kind, how sure (1 most), name (or null)
  each(fn) {
    var known = __known
    for (p in _m) for (a in p.answers) for (r in Dns.read(a[1])[1]) {
      if (r[1] == 12) {
        var meta = r[0].startsWith("_services._dns-sd.")
        var type = Services.type_(meta ? r[2] : r[0])
        var k = known[type]
        if (k == null) k = type == "" || type == "_services._udp" ? null : [type[1..-1].split(".")[0], "", 9]
        if (k != null) {
          var i = r[2].indexOf("._")
          var name = i > 0 && !meta ? r[2][0...i] : null
          if (name != null && type == "_raop._tcp" && name.contains("@")) name = name.split("@")[-1]
          if (name != null && type == "_workstation._tcp") name = name.split(" [")[0]
          fn.call(a[0], k[0], k[1], k[2], name == null ? null : Words.clean(name, 60))
        }
      }
    }
    for (a in _s.answers) {
      for (l in a[1].split("\r\n")) {
        var low = Words.lower(l)
        if (low.startsWith("st:") || low.startsWith("nt:")) {
          if (low.contains("internetgatewaydevice")) fn.call(a[0], "UPnP router", "router", 9, null)
          if (low.contains("mediarenderer")) fn.call(a[0], "Media player", "tv", 7, null)
          if (low.contains("mediaserver")) fn.call(a[0], "Media server", "nas", 7, null)
          if (low.contains("zoneplayer")) fn.call(a[0], "Sonos", "speaker", 1, null)
        }
      }
    }
  }
  // calls fn with address, what, value: "model", "name", "host", "place", "system", "upnp" (where its description is)
  facts(fn) {
    for (p in _m) for (a in p.answers) for (r in Dns.read(a[1])[1]) {
      if (r[1] == 33) {
        fn.call(a[0], "host", Namer.short(r[2].split(":")[0]))
      } else if (r[1] == 16) {
        var t = {}
        for (x in r[4]) {
          var i = x.indexOf("=")
          if (i > 0) t[Words.lower(x[0...i])] = Words.clean(x[i + 1..-1], 80)
        }
        for (k in ["ty", "md", "model", "product", "am"]) if (t[k] != null && t[k] != "") {
          fn.call(a[0], "model", t[k].startsWith("(") && t[k].endsWith(")") ? t[k][1...-1] : t[k])
          break
        }
        if (t["fn"] != null && r[0].contains("_googlecast")) fn.call(a[0], "name", t["fn"])
        if (t["note"] != null && t["ty"] != null) fn.call(a[0], "place", t["note"])
        if (t["usb_mfg"] != null) fn.call(a[0], "maker", t["usb_mfg"])
        if (t["osxvers"] != null) fn.call(a[0], "system", "macOS")
      }
    }
    for (a in _s.answers) {
      var where = ""
      var router = a[1].contains("InternetGatewayDevice")
      for (l in a[1].split("\r\n")) {
        var i = l.indexOf(":")
        var k = i > 0 ? Words.lower(l[0...i]) : ""
        var v = i > 0 ? Words.clean(l[i + 1..-1], 200) : ""
        if (k == "location" && Url.ip(v) == a[0]) where = v
        if (k == "server" && v.contains("/") && !v.startsWith("UPnP")) fn.call(a[0], "system", v.split(" ")[0].split(",")[0].replace("/", " "))
      }
      if (where != "") fn.call(a[0], router ? "upnp router" : "upnp", where)
    }
  }
}
