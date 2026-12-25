// Tools that ask servers on the internet. Each says or shows whom it asks.
import "silden" for Net, Sys, Text
import "Modules/Core/bytes" for Ip, Bytes
import "Modules/Core/draw" for Draw
import "Modules/Core/json" for Json
import "Modules/Core/store" for Store
import "Modules/Core/text" for Words
import "Modules/Network/dns" for Dns, Lookup
import "Modules/Tools/base" for Base

// Who has an address or a name: name servers (Team Cymru's list of networks) and the registries, by way of rdap.org.
class WhoisTool is Base {
  construct new(text, out) {
    super(text, out)
    var s = Words.lower(words[0])
    if (s.contains("://")) s = s.split("://")[1]
    _name = s.split("/")[0].split(":")[0]
    _isIp = Ip.valid(_name)
    resolve(_name)
    _phase = 0
  }
  who_(j) {                                          // the names of those who have to do with it
    var l = Json.at(j, ["entities"])
    if (!(l is List)) return
    for (e in l) {
      var card = Json.at(e, ["vcardArray", 1])
      var roles = Json.at(e, ["roles"])
      if (card is List) for (c in card) if (Json.at(c, [0]) == "fn" && Json.at(c, [3]) is String && c[3] != "") say("  " + Text.left(roles is List ? roles.join(", ") : "", 26) + Words.clean(c[3], 70))
      who_(e)
    }
  }
  tick() {
    if (_phase == 0) {
      if (!ready && !failed) return false
      if (ip != null) {
        if (Ip.private(ip) || Ip.shared(ip)) {
          say("  %(ip) is a private address: it is used in many places and nobody owns it")
          return true
        }
        _as = Lookup.new(Net.info.dns, Dns.reverse(ip).replace(".in-addr.arpa", ".origin.asn.cymru.com"), 16)
      }
      _phase = 1
    }
    if (_phase == 1) {
      if (_as != null) {
        if (!_as.done) return false
        if (_as.value != null) {
          _net = _as.value.split("|").map {|x| x.trim() }.toList
          _as2 = Lookup.new(Net.info.dns, "AS%(_net[0].split(" ")[0]).asn.cymru.com", 16)
        }
      }
      _phase = 2
    }
    if (_phase == 2) {
      if (_as2 != null) {
        if (!_as2.done) return false
        say("  in the network     AS%(_net[0].split(" ")[0]) %(_as2.value == null ? "" : _as2.value.split("|")[-1].trim())")
        if (_net.count > 2) say("  of the addresses   %(_net[1])  %(_net[2])")
      }
      var p = _name.split(".")
      var two = p.count > 2 && p[-1].count == 2 && ["co", "com", "net", "org", "gov", "ac", "edu"].contains(p[-2]) ? 3 : 2
      _reg = _isIp ? _name : p.skip((p.count - two).max(0)).join(".")
      _f = Net.get("https://rdap.org/%(_isIp ? "ip" : "domain")/%(_reg)", "Accept: application/rdap+json\r\n")
      _phase = 3
    }
    if (!_f.done) return false
    var j = _f.ok ? Json.read(_f.body) : null
    if (!(j is Map)) {
      say("  the registry does not say: %(_f.error != "" ? _f.error : (_f.status == 404 ? "it does not know %(_reg)" : "status %(_f.status)"))")
      return true
    }
    if (_isIp) {
      say("  registered as      %(j["name"])  %(j["country"] == null ? "" : j["country"])")
      say("  from, to           %(j["startAddress"]) - %(j["endAddress"])")
    } else {
      say("  %(_reg)")
      var l = Json.at(j, ["events"])
      if (l is List) for (e in l) if (e is Map && e["eventDate"] is String) say("  " + Text.left(e["eventAction"], 26) + Text.cut(e["eventDate"], 10))
      l = Json.at(j, ["nameservers"])
      if (l is List) say("  " + Text.left("name servers", 26) + l.map {|n| Json.at(n, ["ldhName"]) }.join(", "))
    }
    who_(j)
    return true
  }
}

// How fast name servers answer: names many use, and names nobody has asked for before.
class BenchTool is Base {
  construct new(text, out) {
    super(text, out)
    _servers = [["Yours", Net.info.dns], ["Cloudflare", "1.1.1.1"], ["Google", "8.8.8.8"], ["Quad9, blocks malware", "9.9.9.9"], ["OpenDNS", "208.67.222.222"], ["AdGuard, blocks ads", "94.140.14.14"]]
    _names = ["www.google.com", "www.youtube.com", "www.facebook.com", "www.wikipedia.org", "www.netflix.com", "www.microsoft.com", "www.apple.com", "www.vg.no", "www.nrk.no", "www.finn.no", "github.com", "open.spotify.com"]
    _all = []
    _i = 0
    say("  asking %(_servers.count) servers for %(_names.count) known and 5 new names each ...")
  }
  middle_(l) {
    if (l.count == 0) return null
    l.sort()
    return l[(l.count / 2).floor]
  }
  tick() {
    if (_now != null) {
      if (!_now.all {|q| q.done }) return false
      if (_warm) {                                   // the first time only fills the server's memory
        _warm = false
        _now = ask_
        return false
      }
      var fast = []
      var slow = []
      var bad = 0
      for (i in 0..._now.count) {
        var q = _now[i]
        if (q.ms == null) {
          bad = bad + 1
        } else {
          (i < _names.count ? fast : slow).add(q.ms)
        }
      }
      _all.add([_servers[_i], middle_(fast), middle_(slow), bad])
      _i = _i + 1
      _now = null
    }
    if (_i < _servers.count) {
      _warm = true
      _now = ask_
      return false
    }
    say("  " + Text.left("SERVER", 24) + Text.left("ADDRESS", 18) + Text.right("KNOWN", 9) + Text.right("NEW", 9) + Text.right("LOST", 7))
    for (a in _all) say("  " + Text.left(a[0][0], 24) + Text.left(a[0][1], 18) + Text.right(Draw.ms(a[1]), 9) + Text.right(Draw.ms(a[2]), 9) + Text.right("%(a[3])", 7))
    var l = _all.where {|a| a[1] != null && a[3] < 4 }.toList
    if (l.count == 0) {
      say("  None answered well. Some networks let nobody ask other name servers than their own.")
      return true
    }
    var best = l.reduce {|a, b| cost_(b) < cost_(a) ? b : a }
    var mine = _all[0]
    if (mine[1] != null && cost_(mine) - cost_(best) < 8) {
      say("  Yours is as good as the fastest: nothing to change.")
    } else {
      say("  %(best[0][0]) (%(best[0][1])) is the fastest. Set it in the router and everybody at home gets it.")
    }
    return true
  }
  cost_(a) { a[1] + 0.3 * (a[2] || 100) }
  ask_ {
    var l = _names.toList
    if (!_warm) for (k in 0...5) l.add("nt%(Net.random)%(Net.random).example.com")
    return l.map {|n| Lookup.new(_servers[_i][1], n, 1) }.toList
  }
}

// What the name server here refuses to find, compared with one that blocks nothing.
class FilterTool is Base {
  construct new(text, out) {
    super(text, out)
    _list = []
    for (t in [["ads", "doubleclick.net"], ["ads", "pagead2.googlesyndication.com"], ["tracking", "google-analytics.com"], ["tracking", "bat.bing.com"], ["tracking", "pixel.facebook.com"], ["fraud (test)", "internetbadguys.com"], ["malware (test)", "malware.wicar.org"], ["ordinary", "www.nrk.no"], ["ordinary", "www.microsoft.com"]]) _list.add([t[0], t[1], Lookup.new(Net.info.dns, t[1], 1), Lookup.new("1.1.1.1", t[1], 1)])
  }
  tick() {
    if (!_list.all {|t| t[2].done && t[3].done }) return false
    var n = 0
    var all = 0
    for (t in _list) {
      var mine = t[2].value
      var other = t[3].value
      var blocked = other != null && t[2].ms != null && (mine == null || Ip.private(mine) || mine.startsWith("0."))
      var word = t[2].ms == null ? "no answer" : (other == null && mine == null ? "does not exist any more" : (blocked ? "blocked" : "not blocked"))
      if (t[0] != "ordinary" && other != null) {
        all = all + 1
        if (blocked) n = n + 1
      }
      say("  " + Text.left(t[0], 16) + Text.left(t[1], 32) + word + (blocked && t[0] == "ordinary" ? "   too strict?" : ""))
    }
    say(all == 0 ? "  The name servers did not answer, so this says nothing." : n == 0 ? "  Your name server blocks nothing. Quad9 (9.9.9.9) blocks malware, AdGuard (94.140.14.14) also ads; set one in the router." : "  Your name server blocks %(n) of %(all).")
    return true
  }
}

// Is it me or them? A page from each of the services many use.
class BoardTool is Base {
  construct new(text, out) {
    super(text, out)
    _left = [["Google", "www.google.com"], ["YouTube", "www.youtube.com"], ["Outlook", "outlook.office.com"], ["Teams", "teams.microsoft.com"], ["Netflix", "www.netflix.com"], ["Spotify", "open.spotify.com"], ["Steam", "store.steampowered.com"], ["Discord", "discord.com"], ["Twitch", "www.twitch.tv"], ["iCloud", "www.icloud.com"], ["WhatsApp", "web.whatsapp.com"], ["Facebook", "www.facebook.com"], ["GitHub", "github.com"], ["Cloudflare", "www.cloudflare.com"], ["BankID", "www.bankid.no"], ["Vipps", "vipps.no"], ["NRK", "www.nrk.no"], ["Altinn", "www.altinn.no"], ["Finn", "www.finn.no"]]
    _open = []
    _down = []
    _up = 0
    say("  asking %(_left.count) services ...")
  }
  tick() {
    var still = []
    for (o in _open) {
      var f = o[1]
      if (!f.done && Sys.ticks - o[2] < 12000) {
        still.add(o)
      } else {
        var ok = f.done && f.status > 0 && f.status < 500    // "not allowed" is an answer as well
        if (!f.done) f.cancel()
        if (ok) {
          _up = _up + 1
        } else {
          _down.add(o[0][0])
        }
        say("  " + Text.left(o[0][0], 14) + (ok ? "answers after %(Draw.ms(f.ms))" : "DOWN  " + (!f.done ? "no answer in 12 s" : (f.status >= 500 ? "their server says error %(f.status)" : f.error))))
      }
    }
    _open = still
    while (_open.count < 5 && _left.count > 0) {
      var s = _left.removeAt(0)
      _open.add([s, Net.get("https://%(s[1])/"), Sys.ticks])
    }
    if (_open.count > 0) return false
    if (_down.count == 0) {
      say("  Everything answers. If something still fails, it is the app or your account.")
    } else if (_up < 3) {
      say("  It is you: almost nothing answers. HEALTH and Health check say where it stops.")
    } else {
      say("  It is them: your connection works, but not %(_down.join(", ")).")
    }
    return true
  }
}

// From the router and outwards, in the order things are needed.
class HealthTool is Base {
  construct new(text, out) {
    super(text, out)
    var i = Net.info
    if (!i.online) {
      say("  not connected to any network")
      _none = true
      return
    }
    _near = (0..4).map {|k| Net.ping(i.gateway, 1500) }.toList
    _far = (0..4).map {|k| Net.ping(k % 2 == 0 ? "1.1.1.1" : "8.8.8.8", 1500) }.toList
    _dns = Lookup.new(i.dns, "one.one.one.one", 1)
    _google = Lookup.new(i.dns, "dns.google", 1)
    _odd = Lookup.new(i.dns, "nothing-%(Net.random)-%(Net.random).example.com", 1)
    _time = Lookup.new(i.dns, "pool.ntp.org", 1)
    _portal = Net.get("http://connectivitycheck.gstatic.com/generate_204")
    _web = Net.get(Store.get("speed") + "/cdn-cgi/trace")
    _t = Sys.ticks
  }
  line_(ok, name, words) {
    say("  " + (ok == null ? "? " : (ok ? "● " : "! ")) + Text.left(name, 18) + words)
    if (ok == false) _bad = (_bad || 0) + 1
  }
  tick() {
    if (_none) return true
    var late = Sys.ticks - _t > 12000
    if (!_near.all {|p| p.done } || !_far.all {|p| p.done } || !_dns.done || !_google.done || !_odd.done || !_time.done) return false
    if (_time.value != null && _ntp == null) _ntp = Net.udp(_time.value, 123, String.fromByte(35) + "\0" * 47, 2000)
    if (_ntp != null && !_ntp.done) return false
    if (!late && (!_portal.done || !_web.done)) return false
    var near = _near.where {|p| p.ok }.map {|p| p.ms }.toList
    line_(near.count > 3, "router", near.count == 0 ? "does not answer: Wi-Fi, cable, or the router itself" : "%(near.count) of 5 answers, %(Draw.ms(near.reduce {|a, b| a + b } / near.count))")
    var far = _far.where {|p| p.ok }.map {|p| p.ms }.toList
    line_(far.count > 3, "internet", far.count == 0 ? "does not answer" + (near.count > 0 ? ": the fault is behind the router" : "") : "%(far.count) of 5 answers, %(Draw.ms(far.reduce {|a, b| a + b } / far.count))")
    line_(_dns.ms != null, "names", _dns.ms == null ? "%(Net.info.dns) does not answer: %(_dns.error)" : "%(Net.info.dns) answers in %(Draw.ms(_dns.ms))")
    if (_dns.value != null) {
      var right = ["1.1.1.1", "1.0.0.1"].contains(_dns.value) && (_google.value == null || ["8.8.8.8", "8.8.4.4"].contains(_google.value))
      line_(right && _odd.value == null, "honest names", !right ? "known names get wrong addresses: %(_dns.value), %(_google.value)" : (_odd.value == null ? "known names are right, and what does not exist is not found" : "names that do not exist get an address (%(_odd.value))"))
    }
    if (_portal.done && _portal.status == 204) {
      line_(true, "nothing between", "no log-in page or filter in the way of the web")
    } else {
      line_(_portal.done && _portal.status > 0 ? false : null, "nothing between", _portal.done && _portal.status > 0 ? "something else answered (status %(_portal.status)): a log-in page for the Wi-Fi? Open any page in WEB" : "no answer from the test page")
    }
    line_(_web.done && _web.ok, "web", _web.done && _web.ok ? "encrypted pages come, after %(Draw.ms(_web.ms))" : (_web.done && _web.error != "" ? _web.error : "no answer"))
    if (_ntp != null && _ntp.ok && _ntp.answers.count > 0 && _ntp.answers[0][1].bytes.count >= 48) {
      var s = Bytes.u32(_ntp.answers[0][1].bytes, 40) - 2208988800
      var off = Sys.time.minute * 60 + Sys.time.second - s % 3600
      if (off > 1800) off = off - 3600
      if (off < -1800) off = off + 3600
      line_(off.abs < 5, "clock", off.abs < 5 ? "right" : "%(off.abs) s wrong: encrypted pages may fail")
    }
    var m = Base.engine.monitor
    if (m.targets.count > 1) {
      var st = m.targets[1].stats(300)
      line_(st[3] <= 1 && (st[2] == null || st[2] < 30), "steady", "%((st[3] * 10).round / 10)\% lost and %(Draw.ms(st[2])) jitter in the last five minutes")
    }
    for (p in [_portal, _web]) p.cancel()
    say(_bad == null ? "  All is well." : "  Start with the first line that has a !")
    return true
  }
}

// How far it is to where games are run. The time of a greeting to port 443, which also works where ping is blocked.
class GamesTool is Base {
  construct new(text, out) {
    super(text, out)
    _list = []
    for (g in [["Xbox", "xsts.auth.xboxlive.com"], ["PlayStation", "auth.api.sonyentertainmentnetwork.com"], ["Steam", "api.steampowered.com"], ["Epic Games", "account-public-service-prod.ol.epicgames.com"], ["Battle.net Europe", "eu.battle.net"], ["Riot Games", "auth.riotgames.com"], ["EA", "accounts.ea.com"], ["Amazon, Stockholm", "dynamodb.eu-north-1.amazonaws.com"], ["Amazon, Frankfurt", "dynamodb.eu-central-1.amazonaws.com"], ["Amazon, Ireland", "dynamodb.eu-west-1.amazonaws.com"], ["Amazon, London", "dynamodb.eu-west-2.amazonaws.com"], ["Amazon, Virginia", "dynamodb.us-east-1.amazonaws.com"], ["Amazon, Oregon", "dynamodb.us-west-2.amazonaws.com"]]) _list.add([g[0], Lookup.new(Net.info.dns, g[1], 1), [], 0])
    _round = 0
    say("  greeting %(_list.count) places 6 times ...")
  }
  tick() {
    if (!_list.all {|g| g[1].done }) return false
    if (_now != null) {
      if (!_now.all {|p| p[1].done }) return false
      for (p in _now) {
        if (p[1].ok) {
          p[0][2].add(p[1].ms)
        } else {
          p[0][3] = p[0][3] + 1
        }
      }
      _round = _round + 1
      _now = null
    }
    if (_round < 6) {
      _now = _list.where {|g| g[1].value != null }.map {|g| [g, Net.tcp(g[1].value, 443, 1500)] }.toList
      return false
    }
    for (g in _list) if (g[2].count > 0) g[2].sort()
    _list.sort {|a, b| time_(a) < time_(b) }
    say("  " + Text.left("WHERE", 22) + Text.right("USUAL", 9) + Text.right("BEST", 9) + Text.right("WORST", 9))
    for (g in _list) {
      var t = time_(g)
      if (g[2].count == 0) {
        say("  " + Text.left(g[0], 22) + (g[1].value == null ? "name not found" : "no answer"))
      } else {
        say("  " + Text.left(g[0], 22) + Text.right(Draw.ms(t), 9) + Text.right(Draw.ms(g[2][0]), 9) + Text.right(Draw.ms(g[2][-1]), 9) + "   " + (t < 30 ? "excellent" : (t < 60 ? "good" : (t < 100 ? "playable" : "slow"))) + (g[2][-1] - g[2][0] > 30 ? ", unsteady" : ""))
      }
    }
    say("  Many games run in Amazon's halls: the nearest of those says most.")
    return true
  }
  time_(g) { g[2].count == 0 ? 99999 : g[2][(g[2].count / 2).floor] }
}

// What those who search the whole internet for open ports have written down about our address (Shodan's free list).
class SeenTool is Base {
  construct new(text, out) {
    super(text, out)
    var own = Base.engine.public
    _ip = words.count > 0 ? words[0] : (own == null ? "" : own[0])
    if (!Ip.valid(_ip) || Ip.private(_ip)) {
      say("  that needs a public address: type one, or set publicip=on in the settings (S) to have ours found")
      _ip = null
    } else {
      _f = Net.get("https://internetdb.shodan.io/" + _ip)
    }
  }
  tick() {
    if (_f == null) return true
    if (!_f.done) return false
    var j = Json.read(_f.body)
    var ports = Json.at(j, ["ports"])
    if (_f.status == 404) {
      say("  nothing is known about %(_ip): no open ports have been seen. That is how it should be.")
    } else if (!(ports is List)) {
      say("  no answer: %(_f.error == "" ? "status %(_f.status)" : _f.error)")
    } else {
      say("  %(_ip)  %(Json.at(j, ["hostnames"]) is List ? Words.clean(j["hostnames"].join(", "), 80) : "")")
      say("  open ports seen from outside: " + (ports.count == 0 ? "none" : ports.join(", ")))
      var v = Json.at(j, ["vulns"])
      if (v is List && v.count > 0) say("  known weaknesses: " + Words.clean(v.take(12).join(", "), 200))
      if (ports.count > 0) say("  If you did not open them yourself, look at Router above and at the router's own page.")
    }
    return true
  }
}
