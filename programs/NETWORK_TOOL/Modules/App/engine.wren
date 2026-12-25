// What goes on behind the pages: which network this is, who is on it, whether it works. Before scan() it only asks for the router's
// hardware address, to know which network this is; nobody else is asked anything.
import "silden" for Net, Sys
import "Modules/Core/bytes" for Ip
import "Modules/Core/store" for Store, Events
import "Modules/Network/discovery" for Discovery
import "Modules/Network/inquirer" for Inquirer
import "Modules/Network/monitor" for Monitor
import "Modules/Network/presence" for Presence
import "Modules/Network/path" for Path
import "Modules/Network/speed" for Speed
import "Modules/Security/checks" for Checks

class Engine {
  construct new() {
    Store.load
    _name = ""
    _public = null
    _signal = []
    _awake = false
    fresh_()
  }
  fresh_() {
    _discovery = Discovery.new()
    _inquirer = Inquirer.new(_discovery)
    _presence = Presence.new(_discovery)
    _monitor = Monitor.new()
    _path = Path.new()
    _speed = Speed.new()
    _checks = Checks.new(_discovery)
    _rounds = 0
  }
  discovery { _discovery }
  inquirer { _inquirer }
  presence { _presence }
  monitor { _monitor }
  path { _path }
  speed { _speed }
  checks { _checks }
  info { _info }
  name { _name }                                     // of the network
  online { _info != null && _info.online }
  public { _public }                                 // [address, country] or null
  signal { _signal }                                 // of the Wi-Fi, dBm, one a second

  // looks for devices once, and from then on watches the connection
  scan() {
    _wish = true
    if (_name != "") begin_()
  }
  begin_() {
    _wish = false
    watch()
    _discovery.now()
  }
  watch() {                                          // the router and the internet, second by second
    if (_name == "") return
    _awake = true
    if (_monitor.on) return
    _monitor.start(_info)
    if (_public == null && Store.get("publicip") == "on") _where = Net.get(Store.get("speed") + "/cdn-cgi/trace")
  }
  scanning { _wish == true || _discovery.busy }
  awake { _awake }                                   // a scan was asked for on this network
  again { _discovery.again }
  again=(v) {
    _discovery.again = v
    if (v && _discovery.rounds == 0) scan()
  }

  tick() {
    Events.save()
    _info = Net.info
    // another network, or none: start afresh. The router's hardware address tells one network from another
    var here = _info.online ? _info.ip + _info.gateway : ""
    if (here != _here) {
      _here = here
      if (_name != "") _before = [_name, _discovery.again]
      _name = ""
      Store.network = ""
      if (_monitor != null) _monitor.stop()
      fresh_()
      _ask = here == "" ? null : Net.arp(_info.gateway, 3000)
      _public = null
      _where = null
    }
    if (here == "") return
    if (_ask != null) {
      if (!_ask.done) return
      var wifi = null
      for (w in Net.wifi) if (w.connected) wifi = w.name
      var mac = _ask.mac == null ? "unknown" : _ask.mac.replace(":", "")[6..-1]
      _name = (wifi == null || wifi == "" ? "Cable" : wifi) + "-" + mac
      _ask = null
      Store.network = _name
      Events.load()
      _discovery.load()
      _speed.load()
      _monitor.load()
      // the same network again, after a moment without: go on as before. Another one waits until it is asked for
      _awake = _awake && _before != null && _before[0] == _name
      if (_awake) {
        _discovery.again = _before[1]
        watch()
        if (_before[1]) _discovery.now()
      }
      if (_wish == true) begin_()
    }
    if (_where != null && _where.done) {
      if (_where.ok) {
        var ip = null
        var land = ""
        for (l in _where.body.split("\n")) {
          if (l.startsWith("ip=")) ip = l[3..-1]
          if (l.startsWith("loc=")) land = l[4..-1]
        }
        if (ip != null && Ip.valid(ip)) {
          _public = [ip, land]
          var before = Store.read("public.txt")
          if (before.count > 0 && before[-1][1] != ip) Events.add("internet", "The public address was %(before[-1][1]) and is %(ip) now")
          if (before.count == 0 || before[-1][1] != ip) {
            before.add([Sys.time.toString, ip, land])
            Store.write("public.txt", before.skip((before.count - 50).max(0)).toList)
          }
        }
      }
      _where = null
    }
    _monitor.tick(_speed.phase != "", _signal.count == 0 ? null : _signal[-1])
    if (_speed.phase == "") {                          // not both at once: the test wants the line for itself
      _discovery.tick()
      _inquirer.tick()
    }
    _presence.tick()
    _path.tick()
    _speed.tick()
    _checks.tick()
    if (_discovery.rounds != _rounds) {
      _rounds = _discovery.rounds
      _checks.watch()
    }
    // how far away every device is, one after the other
    if (_awake && (_far == null || Sys.ticks > _farNext)) {
      _farNext = Sys.ticks + 5000
      _far = _discovery.devices.where {|d| d.online && !d.own }.map {|d| [d, Net.ping(d.ip, 1000)] }.toList
    }
    if (_far != null && _far.count > 0) _far = _far.where {|f|
      if (!f[1].done) return true
      f[0].time(f[1].ok ? f[1].ms : null)
      return false
    }.toList
    if (_signalNext == null || Sys.ticks > _signalNext) {
      _signalNext = Sys.ticks + 1000
      for (w in Net.wifi) if (w.connected) _signal.add(w.signal)
      if (_signal.count > 600) _signal.removeAt(0)
    }
  }
  save() {
    if (Store.network == null || Store.network == "") return
    _discovery.save()
    _presence.save()
    _monitor.save()
  }
}
