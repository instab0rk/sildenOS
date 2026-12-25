// Who is on the network: asks every address (ARP), then the new ones for their names and services.
import "silden" for Net, Sys
import "Modules/Core/bytes" for Ip
import "Modules/Core/store" for Store, Events
import "Modules/Network/dns" for Namer, Services
import "Modules/Network/vendors" for Vendors

class Device {
  construct new(mac) {
    _mac = mac
    _ip = ""
    _name = ""
    _label = ""
    _note = ""
    _kind = ""
    _first = Sys.time.toString
    _last = _first
    _services = []
    _ports = []
    _vendor = Vendors.find(mac)
    _online = false
    _missed = 0
    _times = []
  }
  construct load(r) {
    _mac = r[0]
    _ip = r[1]
    _name = r[2]
    _label = r[3]
    _kind = r[4]
    _first = r[5]
    _last = r[6]
    _note = r[7]
    _services = r[8] == "" ? [] : r[8].split(", ")
    _ports = r.count > 9 && r[9] != "" ? r[9].split(" ").map {|p| Num.fromString(p) }.toList : []
    _vendor = Vendors.find(_mac)
    _online = false
    _missed = 9
    _times = []
  }
  row { [_mac, _ip, _name, _label, _kind, _first, _last, _note, _services.join(", "), _ports.join(" ")] }
  mac { _mac }
  ip { _ip }
  ip=(v) { _ip = v }
  name { _name }
  name=(v) { _name = v }
  label { _label }
  label=(v) { _label = v }
  note { _note }
  note=(v) { _note = v }
  vendor { _vendor }
  kind {
    if (_router) return "router"
    if (_own) return "this PC"
    return _kind != "" ? _kind : Vendors.kind(_vendor, _name)
  }
  kind=(v) { _kind = v }
  first { _first }
  last { _last }
  services { _services }
  ports { _ports }
  ports=(v) { _ports = v }
  online { _online }
  router { _router == true }
  router=(v) { _router = v }
  own { _own == true }
  own=(v) { _own = v }
  ms { _times.count == 0 ? null : _times[-1] }
  times { _times }
  time(v) {
    _times.add(v)
    if (_times.count > 120) _times.removeAt(0)
  }
  seen(ip) {
    _ip = ip
    _online = true
    _missed = 0
    _last = Sys.time.toString
  }
  missed() {
    _missed = _missed + 1
    if (_missed >= 3 && _online) {
      _online = false
      return true
    }
    return false
  }
  // what to call it
  title { _label != "" ? _label : (_name != "" ? _name : (router ? "Router" : (_vendor != "" && _vendor != "private address" ? _vendor : "Unknown " + _mac[-5..-1]))) }
  named { _label != "" || _name != "" }
  service(s) {
    if (!_services.contains(s)) _services.add(s)
  }
}

class Discovery {
  construct new() {
    _devices = []
    _state = "waiting"
    _next = 0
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
  byIp(ip) {
    for (d in _devices) if (d.ip == ip && d.online) return d
    return null
  }
  load() {
    _devices = Store.read("devices.txt").where {|r| r.count >= 9 }.map {|r| Device.load(r) }.toList
    _known = _devices.count > 0
  }
  save() { Store.write("devices.txt", _devices.map {|d| d.row }) }
  now() { _next = 0 }
  forget(d) {
    _devices.remove(d)
    save()
  }
  sort_() { _devices.sort {|a, b| (Ip.num(a.ip) || 0) < (Ip.num(b.ip) || 0) } }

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
      if (Sys.ticks < _next) return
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
        if (d != null && name != null && name != "" && name != d.ip) d.name = name
      }
    }
    _names = left
    if (_services != null && _services.done) {
      _services.each {|ip, service, kind, name|
        var d = byIp(ip)
        if (d != null) {
          d.service(service)
          if (kind != "" && !d.router) d.kind = kind
          if (name != null && name != "" && (d.name == "" || ["tv", "speaker", "printer"].contains(kind))) d.name = name
        }
      }
      _services = null
    }
    if (_names.count == 0 && _services == null) {
      _state = "%(online) devices"
      _probes = null
      _rounds = _rounds + 1
      _next = Sys.ticks + Store.num("scan", 20) * 1000
      if (_changed) save()
      _changed = false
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
        if (_known) Events.add("device", "New on the network: %(e.key)  %(e.value)  %(d.vendor)")
        fresh.add(d)
        _changed = true
      } else if (!d.online && _rounds > 0) {
        Events.add("device", "Back: %(d.title) (%(e.key))")
      }
      if (d.ip != e.key) _changed = true
      d.seen(e.key)
      d.router = e.key == _info.gateway
      d.own = e.key == _info.ip
    }
    for (d in _devices) if (!macs.containsKey(d.mac) && d.missed() && _rounds > 0) Events.add("device", "Gone: %(d.title) (%(d.ip))")
    _known = true
    sort_()
    _state = "asking for names"
    var ask = _devices.where {|d| d.online && !d.own && (d.name == "" || _rounds % 20 == 0) }.toList
    _names = ask.map {|d| Namer.new(d.ip, _info.dns) }.toList
    var own = byIp(_info.ip)
    if (own != null) own.name = "sildenOS"
    if (_rounds % 5 == 0 || fresh.count > 0) _services = Services.new()
  }
}
