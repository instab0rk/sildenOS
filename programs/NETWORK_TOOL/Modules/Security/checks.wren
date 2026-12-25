// How safe is this network? Nothing is attacked: ports are greeted, names are asked for, and what is known is compared.
import "silden" for Net, Sys
import "Modules/Core/bytes" for Ip
import "Modules/Core/store" for Store, Events
import "Modules/Network/dns" for Lookup
import "Modules/Tools/ports" for Ports
import "Modules/Network/identify" for Identify
import "Modules/Network/upnp" for Igd

class Finding {
  construct new(level, title, text) {
    _level = level
    _title = title
    _text = text
    _fresh = false
  }
  fresh { _fresh }                                   // it was not there the last time
  fresh=(v) { _fresh = v }
  level { _level }                                   // 0 fine, 1 worth knowing, 2 look at it, 3 do something
  title { _title }
  text { _text }
}

class Checks {
  construct new(discovery) {
    _discovery = discovery
    _list = []
    _running = false
    _when = ""
    _gone = []
  }
  list { _list }
  running { _running }
  when { _when }
  gone { _gone }                                     // what was wrong the last time and is not now
  progress { !_running ? 1 : (_scans.count == 0 ? 0 : 1 - _wait.count / _scans.count) }
  score {
    var s = 100
    for (f in _list) s = s - [0, 3, 12, 30][f.level]
    return s.max(0)
  }
  grade {
    var s = score
    return s >= 90 ? "A" : (s >= 75 ? "B" : (s >= 55 ? "C" : (s >= 35 ? "D" : "E")))
  }
  add_(level, title, text) { _list.add(Finding.new(level, title, text)) }

  // somebody else suddenly has the router's address: looked at after every round of discovery
  watch() {
    var r = _discovery.router
    if (r == null) return
    var before = Store.read("router.txt")
    if (before.count == 0) {
      Store.write("router.txt", [[r.mac, r.ip]])
    } else if (before[0][0] != r.mac && _warned != r.mac) {
      _warned = r.mac
      Events.add("security", "The router's hardware address was %(before[0][0]) and is %(r.mac) now")
      Sys.status(10, "NETWORK_TOOL: the router's hardware address has changed. A new router, or somebody pretending to be it?")
    }
  }

  start() {
    _running = true
    _list = []
    var info = Net.info
    _scans = _discovery.devices.where {|d| d.online && !d.own }.map {|d| [d, Ports.common(d.ip)] }.toList
    _wait = _scans.toList
    _odd = "nothing-%(Net.random)-%(Net.random).example.com"
    _dns = Lookup.new(info.dns, _odd, 1)
    _nobody = Lookup.new("192.0.2.53", "example.com", 1)             // an address kept free for examples: nobody can answer there
    _mine = Lookup.new(info.dns, "one.one.one.one", 1)
    _signed = Lookup.new(info.dns, "dnssec-failed.org", 1)           // its signature is wrong on purpose
    _inside = Lookup.new(info.dns, "192.168.1.1.nip.io", 1)          // a name out there that points in here
    _igd = null
    if (_discovery.router != null && _discovery.router.location != "") _igd = Igd.new(_discovery.router.location)
    _way = (1..3).map {|i| Net.ping("1.1.1.1", i, 1500) }.toList
  }
  // everybody who is here now is yours; those who come later stand out
  approve() {
    var n = 0
    for (d in _discovery.devices) if (d.online && !d.approved) {
      d.fact("approved", "yes")
      n = n + 1
    }
    _discovery.save()
    return n
  }
  accept(d) { Store.write("router.txt", [[d.mac, d.ip]]) }

  tick() {
    if (!_running) return
    var left = []
    for (s in _wait) {
      if (left.count < 4) {                              // four devices at a time
        if (!s[1].done) left.add(s)
      } else {
        left.add(s)
      }
    }
    _wait = left
    if (_wait.count > 0 || !_dns.done || !_nobody.done || !_mine.done || !_signed.done || !_inside.done || (_igd != null && !_igd.done) || !_way.all {|p| p.done }) return
    _running = false
    _when = Sys.time.toString

    // the router
    var r = _discovery.router
    var before = Store.read("router.txt")
    if (r != null) {
      if (before.count > 0 && before[0][0] != r.mac) {
        add_(3, "The router is not the one from before", "It was %(before[0][0]), now %(r.mac). A new router? Then press Y. If not, somebody may be listening in (ARP spoofing).")
      } else {
        add_(0, "The router is the same as always", "%(r.mac) %(r.vendor)")
      }
    }
    var twice = {}
    for (d in _discovery.devices) if (d.online) twice[d.ip] = (twice[d.ip] || 0) + 1
    for (e in twice) if (e.value > 1) add_(3, "Two devices say they are %(e.key)", "Either a mistake in the settings, or one of them pretends to be the other.")

    // open ports
    var quiet = 0
    for (s in _scans) {
      var d = s[0]
      d.ports = s[1].open
      var bad = d.ports.where {|p| Ports.risky[p] != null }.toList
      for (p in bad) {
        var k = Ports.risky[p]
        var level = k[0]
        if (d.kind == "nas" && (p == 445 || p == 139)) level = 0
        if (level > 0) add_(level, "%(d.title) (%(d.ip)): port %(p) is open, %(Ports.name(p))", k[1])
      }
      if (bad.count == 0) quiet = quiet + 1
      if (d.router && d.ports.contains(80) && !d.ports.contains(443)) add_(1, "The router's own page is not encrypted", "Whoever is on the network can read its password while you log in. See if it offers https.")
    }
    var old = _scans.where {|s| Identify.factory(s[0]) != null }.map {|s| s[0].title }.toList
    if (old.count > 0) add_(1, "Has the password been changed on: %(old.join(", "))?", "Many devices from their makers come with one that everybody knows. Nothing was tried: this is only a reminder.")
    add_(0, "%(quiet) of %(_scans.count) devices have nothing risky open", "%(Ports.names.count) ports were tried on each.")
    _discovery.save()

    // the ports the router lets in from the internet
    if (_igd != null && _igd.found) {
      if (_igd.maps.count == 0) add_(0, "The router has opened no ports to the inside", "It would do so by itself for a program that asks (UPnP).")
      for (m in _igd.maps) {
        var d = _discovery.byIp(m[2])
        add_(2, "The router lets the internet in to %(d == null ? m[2] : d.title), port %(m[3])", "From port %(m[1]) %(m[0])%(m[4] == "" ? "" : ", for \"%(m[4])\""). Something at home asked for it. If you do not need it, delete it in the router.")
      }
    }

    // who is yours
    var known = _discovery.devices.any {|d| d.fact("approved") != "" }
    var strange = _discovery.devices.where {|d| d.online && !d.approved }.toList
    if (!known) {
      add_(1, "You have not said which devices are yours", "Look through DEVICES. When you know them all, press A here: after that, a new one stands out.")
    } else if (strange.count > 0) {
      add_(2, "Not approved by you: %(strange.map {|d| "%(d.title) (%(d.ip))" }.join(", "))", "Do you know %(strange.count == 1 ? "it" : "them")? A in DEVICES approves one, A here all of them. If not, change the Wi-Fi password.")
    } else {
      add_(0, "All devices here are approved by you", "")
    }

    // names
    if (_dns.ms == null) {
      add_(2, "Your name server does not answer", "%(Net.info.dns): %(_dns.error). Without it no names are found.")
    } else if (_dns.value != null) {
      add_(2, "Your name server invents addresses", "It gave %(_dns.value) for a name that does not exist (%(_odd)). Some operators do that to show advertisements.")
    } else {
      add_(0, "Your name server is honest about names that do not exist", "")
    }
    if (_nobody.answers.count > 0) {
      add_(2, "Something on the way answers all name questions itself", "Even questions to an address where nobody is. The router or the operator reads along and can change answers.")
    } else {
      add_(0, "Name questions go where they are sent", "")
    }
    var one = _mine.value
    if (one != null && one != "1.1.1.1" && one != "1.0.0.1") add_(2, "Your name server gives a wrong address for a known name", "one.one.one.one should be 1.1.1.1, it says %(one).")

    if (_mine.value != null) {
      if (_signed.value != null) {
        add_(1, "Your name server does not check signatures (DNSSEC)", "It gave an address for a name whose signature is wrong. 1.1.1.1, 8.8.8.8 and 9.9.9.9 check; choose one of them in the router.")
      } else {
        add_(0, "Your name server checks signatures (DNSSEC)", "")
      }
      if (_inside.value != null && Ip.private(_inside.value)) add_(1, "Names from outside may point into your network", "Your name server passes on private addresses, which a web page can use to reach devices here (DNS rebinding). Many routers can block it.")
    }

    // how we get out
    for (p in _way) if (p.what == "expired" && Ip.shared(p.from)) add_(1, "Your operator shares one public address between customers", "%(p.from) is on the way (CGNAT). Nobody can reach you from outside, but you cannot host anything either.")
    var second = _way[1]
    if (second.what == "expired" && Ip.private(second.from) && !Ip.inside(second.from, Net.info)) add_(1, "There are two routers after each other", "%(second.from) is the second one. That works, but games and calls may have trouble (double NAT).")

    // Wi-Fi
    for (w in Net.wifi) if (w.connected) {
      var s = w.security
      var weak = {"open": [3, "Everybody nearby can read along."], "WEP": [3, "WEP is broken in minutes."], "WPA1": [2, "WPA1 is outdated."]}[s]
      if (weak != null) {
        add_(weak[0], "The Wi-Fi %(w.name) uses %(s)", weak[1] + " Choose WPA2 or WPA3 in the router.")
      } else {
        add_(0, "The Wi-Fi uses %(s)", s == "WPA2" ? "Good with a long password. WPA3 would be better still." : "")
      }
    }
    if (Sys.firewall == "OFF") {
      add_(2, "SildenOS' own firewall is off", "firewall on  in the terminal switches it on.")
    } else {
      add_(0, "SildenOS' own firewall is on", "")
    }
    _list.sort {|a, b| a.level > b.level }
    // compared with the last time
    var last = Store.read("audit.txt")
    var had = last.skip(1).map {|l| l[0] }.toList
    var now = _list.where {|f| f.level > 0 }.map {|f| f.title }.toList
    if (last.count > 0) for (f in _list) f.fresh = f.level > 0 && !had.contains(f.title)
    _gone = had.where {|t| !now.contains(t) }.toList
    Store.write("audit.txt", [[_when, score]] + now.map {|t| [t] }.toList)
    Events.add("security", "Checked: grade %(grade), %(_list.count {|f| f.level > 1 }) things to look at")
  }
}
