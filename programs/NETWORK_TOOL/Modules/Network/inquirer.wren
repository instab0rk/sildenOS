// Gets to know the devices: every one is asked once a day what it is, four at a time. A few greetings to ports, a ping, its
// UPnP description and the title of its web page; printers, disks and network equipment also over SNMP.
import "silden" for Net, Sys
import "Modules/Core/bytes" for Ip
import "Modules/Core/text" for Words, Xml, Url
import "Modules/Core/store" for Store
import "Modules/Network/snmp" for Snmp
import "Modules/Network/upnp" for Description
import "Modules/Tools/ports" for Ports

class Inquiry {
  static quick { [21, 22, 23, 53, 80, 135, 139, 443, 445, 515, 548, 554, 631, 1400, 1883, 3389, 5000, 5357, 5900, 7000, 8008, 8009, 8080, 8123, 8443, 9100, 32400, 62078] }

  // all: every port of the port scan, and SNMP whatever it is
  construct new(d, all) {
    _d = d
    _all = all
    _list = all ? Ports.names.keys.toList : Inquiry.quick
    _scan = Ports.new(d.ip, _list)
    _ping = Net.ping(d.ip, 1500)
    if (d.location != "") {
      _upnp = Net.get(d.location)
      d.asked = d.location
    }
    _from = Sys.ticks
  }
  device { _d }
  progress { _scan.progress }
  // true when it is finished
  tick() {
    if (!_scan.done) return false
    if (_web == null) {                              // the ports are known: go on with what they offer
      var known = _list
      var l = _d.ports.where {|p| !known.contains(p) }.toList
      l.addAll(_scan.open)
      l.sort()
      _d.ports = l
      _web = []
      for (p in [80, 8080, 5000, 8000]) if (_web.count == 0 && l.contains(p)) _web.add([p, Net.get("http://%(_d.ip)%(p == 80 ? "" : ":%(p)")/")])
      if (_all || ["printer", "nas", "network", "router", ""].contains(_d.kind)) _snmp = Net.udp(_d.ip, 161, Snmp.ask(Snmp.about, false), 1500)
      _from = Sys.ticks
    }
    if (!_ping.done || (_snmp != null && !_snmp.done)) return false
    var late = Sys.ticks - _from > 8000
    if (_upnp != null && !_upnp.done) {
      if (!late) return false
      _upnp.cancel()
      _upnp = null
    }
    if (_web.count > 0 && !_web[0][1].done) {
      if (!late) return false
      _web[0][1].cancel()
      _web.clear()
    }
    if (_ping.ok && _ping.ttl != null) _d.fact("ttl", "%(_ping.ttl)")
    if (_snmp != null) snmp_()
    if (_upnp != null && _upnp.ok) upnp_(Description.read(_d.location, _upnp.body))
    if (_web.count > 0) web_(_web[0][0], _web[0][1])
    _d.fact("looked", Sys.time.date)
    return true
  }
  snmp_() {
    var r = _snmp.ok && _snmp.answers.count > 0 ? Snmp.read(_snmp.answers[0][1]) : []
    if (r.count < 5) return
    if (r[0][2] is String) _d.fact("description", r[0][2])
    if (r[3][2] is String && r[3][2] != "") {
      _d.fact("snmp name", r[3][2])
      if (_d.name == "") _d.name = r[3][2]
    }
    if (r[4][2] is String) _d.fact("place", r[4][2])
    _d.service("SNMP")
  }
  upnp_(u) {
    for (k in ["maker", "model", "firmware", "about"]) if (u[k] != "") _d.fact(k, u[k])
    if (u["type"] != "") _d.fact("upnp type", u["type"])
    if (u["page"] != "") _d.fact("page", u["page"])
    if (u["name"] != "" && !u["name"].contains(_d.ip)) {
      _d.fact("upnp name", u["name"])
      if (_d.name == "") _d.name = u["name"]
    }
    _d.service("UPnP")
  }
  web_(port, f) {
    if (f.error == "" && f.status > 0) {
      var t = Xml.tag(f.body, "title")
      if (t == "") t = Xml.tag(f.body, "TITLE")
      _d.fact("title", t)
    }
    if (_d.fact("page") == "" || Url.ip(_d.fact("page")) != _d.ip) _d.fact("page", "http://%(_d.ip)%(port == 80 ? "" : ":%(port)")/")
  }
}

class Inquirer {
  construct new(discovery) {
    _discovery = discovery
    _open = []
    _want = []
  }
  // look at one closely, now
  ask(d) {
    if (!_open.any {|q| q.device == d }) _open.insert(0, Inquiry.new(d, true))
  }
  about(d) {                                         // the inquiry that goes on about it, or null
    for (q in _open) if (q.device == d) return q
    return null
  }
  busy { _open.count }
  tick() {
    if (_open.count > 0) {
      var n = _open.count
      _open = _open.where {|q| !q.tick() }.toList
      if (_open.count < n) {
        _discovery.sort()
        _discovery.save()
      }
    }
    if (_discovery.rounds == 0 || Store.get("look") == "off" || _open.count >= 4) return
    var today = Sys.time.date
    for (d in _discovery.devices) {
      if (_open.count >= 4) break
      if (d.online && !d.own && (d.fact("looked") != today || (d.location != "" && d.asked != d.location)) && about(d) == null) _open.add(Inquiry.new(d, false))
    }
  }
}
