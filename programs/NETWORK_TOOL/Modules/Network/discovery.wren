// Who is on the network: asks every address (ARP), then the new ones for their names and services. What they are: inquirer and identify.
import "silden" for Net, Sys
import "Modules/Core/bytes" for Ip
import "Modules/Core/store" for Store, Events
import "Modules/Network/dns" for Namer, Services
import "Modules/Network/vendors" for Vendors
import "Modules/Network/identify" for Identify
import "Modules/Core/text" for Order, Words

class Device {
  construct new(mac) {
    start_(mac)
    _first = Sys.time.toString
    _last = _first
    _missed = 0
  }
  construct load(r) {
    start_(r[0])
    _ip = r[1]
    _name = r[2]
    _label = r[3]
    _said = r[4]
    _first = r[5]
    _last = r[6]
    _note = r[7]
    _services = r[8] == "" ? [] : r[8].split(", ")
    _ports = r.count > 9 && r[9] != "" ? r[9].split(" ").map {|p| Num.fromString(p) }.where {|p| p != null }.toList : []
    for (f in r.skip(10)) {
      var i = f.indexOf("=")
      if (i > 0) _facts[f[0...i]] = f[i + 1..-1]
    }
    _missed = 9
  }
  start_(mac) {
    _mac = mac
    _ip = ""
    _name = ""
    _label = ""
    _note = ""
    _said = ""
    _sure = 99
    _services = []
    _ports = []
    _facts = {}
    _vendor = Vendors.find(mac)
    _online = false
    _times = []
    _location = ""
    _asked = ""
  }
  row {
    var r = [_mac, _ip, _name, _label, _said, _first, _last, _note, _services.join(", "), _ports.join(" ")]
    for (f in _facts) r.add(f.key + "=" + f.value)
    return r
  }
  mac { _mac }
  ip { _ip }
  name { _name }
  name=(v) {
    _name = Words.clean(v, 60)
    _what = null
  }
  label { _label }
  label=(v) { _label = Words.clean(v, 60) }
  note { _note }
  note=(v) { _note = Words.clean(v, 200) }
  vendor { _vendor }
  maker { fact("maker") != "" ? fact("maker") : _vendor }
  // What it has told, and what you have said about it. From itself: "model", "maker", "system", "firmware", "about", "description",
  // "page", "title", "place", "host", names by where they come from. From you: "room", "kind", "watch", "approved"
  fact(k) { _facts[k] || "" }
  fact(k, v) {
    v = Words.clean(v, 160)
    if (fact(k) == v) return
    if (v == "") {
      _facts.remove(k)
    } else {
      _facts[k] = v
    }
    _what = null
  }
  // [kind, what it is, how we know], see Identify
  what { _what || (_what = Identify.look(this)) }
  kind { what[0] }
  chosen { fact("kind") }
  room { fact("room") }
  watched { fact("watch") != "" }
  approved { fact("approved") != "" || _own == true || _router == true }
  // what it is by the services it offers; sure: 1 is the most
  said { _said }
  says(kind, sure) {
    if (sure >= _sure || kind == "") return
    _sure = sure
    _said = kind
    _what = null
  }
  location { _location }                             // of its UPnP description
  location=(v) { _location = v }
  asked { _asked }                                   // the one that was read
  asked=(v) { _asked = v }
  first { _first }
  last { _last }
  services { _services }
  ports { _ports }
  ports=(v) {
    _ports = v
    _what = null
  }
  online { _online }
  router { _router == true }
  router=(v) {
    if (_router != v) _what = null
    _router = v
  }
  own { _own == true }
  own=(v) {
    if (_own != v) _what = null
    _own = v
  }
  ms { _times.count == 0 ? null : _times[-1] }
  times { _times }
  time(v) {
    _times.add(v)
    if (_times.count > 120) _times.removeAt(0)
  }
  lost { _times.count == 0 ? 0 : _times.count {|t| t == null } * 100 / _times.count }
  average {
    var l = _times.where {|t| t != null }.toList
    return l.count == 0 ? null : l.reduce {|a, b| a + b } / l.count
  }
  seen(ip) {
    _ip = ip
    _online = true
    _missed = 0
    _last = Sys.time.toString
  }
  // what it is in at most n letters: without the "(printer)" at the end when there is no room for that
  brief(n) {
    var w = what[1]
    var i = w.indexOf(" (")
    return i > 0 && w.count > n ? w[0...i] : w
  }
  here { _online && _missed == 0 }                   // answered the last time everybody was asked
  missed() {
    _missed = _missed + 1
    if (_missed >= 3 && _online) {
      _online = false
      return true
    }
    return false
  }
  // what to call it: your name, its own, or what it is
  title { _label != "" ? _label : (_name != "" ? _name : (router ? "Router" : (what[1] != "not known" && fact("model") != "" ? what[1] : (_vendor != "" && _vendor != "private address" ? _vendor : "Unknown " + _mac[-5..-1])))) }
  named { _label != "" || _name != "" }
  service(s) {
    if (s == "" || _services.contains(s)) return
    _services.add(Words.clean(s, 30).replace(",", ""))
    _what = null
  }
}

class Discovery {
  construct new() {
    _devices = []
    _state = "not scanned yet"
    _next = 0
    _wanted = false
    _again = false
    _found = 0
    _rounds = 0
  }
  devices { _devices }
  state { _state }
  progress { _total == null || _total == 0 ? 0 : 1 - _probes.count / _total }
  rounds { _rounds }
  online { _devices.count {|d| d.online } }
  router {
    for (d in _devices) if (d.router) return d
    return null
  }
  byMac(mac) {
    for (d in _devices) if (d.mac == mac) return d
    return null
  }
  byIp(ip) {                                         // when an address has gone from one to another: the one that has it now
    var old = null
    for (d in _devices) if (d.ip == ip && d.online) {
      if (d.here) return d
      old = d
    }
    return old
  }
  load() {
    _devices = Store.read("devices.txt").where {|r| r.count >= 9 }.map {|r| Device.load(r) }.toList
    _known = _devices.count > 0
  }
  save() { Store.write("devices.txt", _devices.map {|d| d.row }) }
  // nobody is asked before now() was called; again: every minute from then on ("scan" in the settings)
  now() { _wanted = true }
  again { _again }
  again=(v) { _again = v }
  busy { _wanted || _probes != null }
  forget(d) {
    _devices.remove(d)
    save()
  }
  sort() { _devices = Order.by(_devices.map {|d| [Ip.num(d.ip) || 0, d] }.toList) {|a, b| a[0] < b[0] }.map {|e| e[1] }.toList }

  // called a few times a second
  tick() {
    var info = Net.info
    if (!info.online) {
      _state = "no network"
      _probes = null
      _next = 0
      return
    }
    if (_probes == null) {
      if (!_wanted && !(_again && _rounds > 0 && Sys.ticks >= _next)) return
      _wanted = false
      _info = info
      _probes = Ip.hosts(info).where {|ip| ip != info.ip }.map {|ip| Net.arp(ip, 2500) }.toList
      _total = _probes.count
      _answers = {}
      _state = "looking for devices"
      _names = []
      _services = null
      return
    }
    if (_state == "looking for devices") {
      var left = []
      for (p in _probes) {
        if (!p.done) {
          left.add(p)
        } else if (p.ok) {
          _answers[p.ip] = p.mac
        }
      }
      _probes = left
      if (left.count == 0) found_()
      return
    }
    // names and services
    var left = []
    for (n in _names) {
      if (!n.done) {
        left.add(n)
      } else {
        var d = byIp(n.ip)
        var name = n.name
        if (d != null) {
          for (e in n.names) d.fact(e.key, e.value)
          if (name != null && name != "" && name != d.ip) d.name = name
        }
      }
    }
    _names = left
    if (_services != null && _services.done) {
      _services.each {|ip, service, kind, sure, name|
        var d = byIp(ip)
        if (d != null) {
          d.service(service)
          if (!d.router) d.says(kind, sure)
          if (name != null && name != "" && (d.name == "" || ["tv", "speaker", "printer"].contains(kind))) d.name = name
        }
      }
      _services.facts {|ip, k, v|
        var d = byIp(ip)
        if (d != null) {
          if (k == "upnp" || k == "upnp router") {
            if (d.location == "" || k == "upnp router") d.location = v
          } else if (k == "name") {
            d.name = v
          } else if (v != "" && (k != "maker" || d.fact("maker") == "") && (k != "system" || d.fact("system") != "macOS")) {
            d.fact(k, v)
          }
        }
      }
      _services = null
    }
    if (_names.count == 0 && _services == null) {
      _state = online == 1 ? "1 device" : "%(online) devices"
      _probes = null
      _rounds = _rounds + 1
      _next = Sys.ticks + Store.num("scan", 20) * 1000
      if (_changed) save()
      _changed = false
    }
  }

  tell_(d, text) {                                   // one that is watched also gets the status line
    if (d.watched) {
      Events.alert("device", text)
    } else {
      Events.add("device", text)
    }
  }
  found_() {
    _answers[_info.ip] = _info.mac
    var fresh = []
    var macs = {}
    for (e in _answers) {
      var d = byMac(e.value)
      if (macs.containsKey(e.value)) {                 // one device with several addresses: the first counts
        continue
      }
      macs[e.value] = e.key
      if (d == null) {
        d = Device.new(e.value)
        _devices.add(d)
        if (_known) Events.alert("device", "New on the network: %(e.key)  %(e.value)  %(d.vendor)")
        fresh.add(d)
        _changed = true
      } else if (!d.online && _rounds > 0) {
        tell_(d, "Back: %(d.title) (%(e.key))")
      }
      if (d.ip != e.key) _changed = true
      d.seen(e.key)
      d.router = e.key == _info.gateway
      d.own = e.key == _info.ip
    }
    // somebody else has the router's address now: there is only one router
    if (_answers.containsKey(_info.gateway)) for (d in _devices) if (d.router && d.ip == _info.gateway && _answers[_info.gateway] != d.mac) d.router = false
    for (d in _devices) if (!macs.containsKey(d.mac) && d.missed() && _rounds > 0) tell_(d, "Gone: %(d.title) (%(d.ip))")
    _known = true
    sort()
    _state = "asking for names"
    var ask = _devices.where {|d| d.online && !d.own && (d.name == "" || _rounds % 20 == 0) }.toList
    _names = ask.map {|d| Namer.new(d.ip, _info.dns) }.toList
    var own = byIp(_info.ip)
    if (own != null) own.name = "sildenOS"
    if (_rounds % 5 == 0 || fresh.count > 0) _services = Services.new()
  }
}
