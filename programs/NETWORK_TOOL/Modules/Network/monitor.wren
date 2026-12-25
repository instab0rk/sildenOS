// Is it working? The router and the internet are pinged every second; what fails is noted, and every minute goes into the history.
import "silden" for Net, Sys
import "Modules/Core/store" for Store, Events

class Target {
  construct new(name, ip) {
    _name = name
    _ip = ip
    _v = []
    _open = []
    _bad = 0
    _sum = 0
    _n = 0
    _lost = 0
  }
  name { _name }
  ip { _ip }
  values { _v }                                      // milliseconds, null: no answer; the newest last
  bad { _bad }                                       // how many in a row
  last { _v.count == 0 ? null : _v[-1] }
  ping() { _open.add(Net.ping(_ip, 1500)) }
  tick() {
    while (_open.count > 0 && _open[0].done) {
      var p = _open.removeAt(0)
      var ms = p.ok ? p.ms : null
      _v.add(ms)
      if (_v.count > 900) _v.removeAt(0)
      _n = _n + 1
      if (ms == null) {
        _bad = _bad + 1
        _lost = _lost + 1
      } else {
        _bad = 0
        _sum = _sum + ms
      }
    }
  }
  // the usual answer time: half of the last five minutes were faster; null until twenty have come
  usual {
    var l = _v.skip((_v.count - 300).max(0)).where {|x| x != null }.toList
    if (l.count < 20) return null
    l.sort()
    return l[(l.count / 2).floor]
  }
  // [average, worst, jitter, loss in percent] of the last n
  stats(n) {
    var from = (_v.count - n).max(0)
    var sum = 0
    var good = 0
    var worst = 0
    var jitter = 0
    var before = null
    for (i in from..._v.count) {
      var x = _v[i]
      if (x != null) {
        sum = sum + x
        good = good + 1
        worst = worst.max(x)
        if (before != null) jitter = jitter + (x - before).abs
        before = x
      }
    }
    var all = _v.count - from
    return [good == 0 ? null : sum / good, good == 0 ? null : worst, good < 2 ? null : jitter / (good - 1), all == 0 ? 0 : (all - good) * 100 / all]
  }
  // the minute that is over: [average or null, loss in percent]
  minute() {
    var good = _n - _lost
    var r = [good == 0 ? null : _sum / good, _n == 0 ? null : _lost * 100 / _n]
    _sum = 0
    _n = 0
    _lost = 0
    return r
  }
}

class Monitor {
  construct new() {
    _targets = []
    _history = []
    _outages = []
    _slow = []
    _next = 0
    _minute = 0
  }
  targets { _targets }
  history { _history }                               // a line for each minute: [time, ms or null, loss, "ok" "router" or "internet"]
  outages { _outages }                               // [from, seconds, what]
  slow { _slow }                                     // moments when everything took long: [from, seconds, worst ms, usual ms, why]
  start(info) {
    _targets = [Target.new("Router", info.gateway)]
    for (t in Store.get("targets").split(" ")) if (t != "" && t != info.gateway) _targets.add(Target.new({"1.1.1.1": "Cloudflare", "8.8.8.8": "Google", "9.9.9.9": "Quad9"}[t] || t, t))
    _down = null
    _minute = Sys.ticks + 60000
    load()
    _saved = Sys.ticks
  }
  on { _targets.count > 0 }
  load() {
    _history = Store.read("history.txt").where {|r| r.count == 4 }.map {|r| [r[0], Num.fromString(r[1]), Num.fromString(r[2]), r[3]] }.toList
    _outages = Store.read("outages.txt").where {|r| r.count == 3 }.map {|r| [r[0], Num.fromString(r[1]), r[2]] }.toList
    _slow = Store.read("slow.txt").where {|r| r.count == 5 }.map {|r| [r[0], Num.fromString(r[1]), Num.fromString(r[2]), Num.fromString(r[3]), r[4]] }.toList
  }
  stop() {
    _peak = null
    _usual = null
    _targets = []
    _down = null
  }
  internetBad {                                      // nobody out there has answered lately: how many times in a row
    var least = null
    for (t in _targets.skip(1)) least = least == null ? t.bad : least.min(t.bad)
    return least == null ? 0 : least
  }
  state {
    if (_targets.count == 0) return "no network"
    if (_targets[0].values.count == 0) return "checking"
    if (internetBad < 3) return "ok"
    return _targets[0].bad >= 3 ? "router" : "internet"
  }
  down { _down }
  // everything on the internet answers late: when, how long, and whether the fault is here at home. testing: the speed test is on
  slow_(testing, signal) {
    if (_targets.count < 2) return
    if (_usual == null || Sys.ticks > _usualNext) {
      _usualNext = Sys.ticks + 15000
      _usual = _targets.map {|t| t.usual }.toList
    }
    var least = null                                 // of the newest answers
    var usual = null
    for (i in 1..._targets.count) {
      var v = _targets[i].last
      if (v != null && _usual[i] != null && (least == null || v < least)) {
        least = v
        usual = _usual[i]
      }
    }
    if (least == null) return
    if (least >= (usual * 3).max(usual + 60)) {
      if (_peak == null) {
        var r = _targets[0].last
        var u = _usual[0]
        var why = testing ? "the speed test was running" : (r != null && u != null && r >= (u * 3).max(u + 30) ? "the router was slow too (%(r.round) ms): Wi-Fi or this network%(signal != null && signal < -73 ? ", the signal is weak" : "")" : "the router was fast: the operator, or somebody here fills the line")
        _peak = [Sys.time.toString, Sys.ticks, least, usual, why]
      }
      _peak[2] = _peak[2].max(least)
      _late = Sys.ticks
    } else if (_peak != null && Sys.ticks - _late > 5000) {
      _slow.add([_peak[0], ((_late - _peak[1]) / 1000).round + 1, _peak[2].round, _peak[3].round, _peak[4]])
      while (_slow.count > 200) _slow.removeAt(0)
      Store.write("slow.txt", _slow)
      _peak = null
    }
  }
  tick(testing, signal) {
    if (_targets.count == 0) return
    if (Sys.ticks >= _next) {
      _next = Sys.ticks + 1000
      for (t in _targets) t.ping()
    }
    for (t in _targets) t.tick()
    slow_(testing, signal)
    var s = state
    if (s == "router" || s == "internet") {
      if (_down == null) {
        _down = [Sys.time.toString, Sys.ticks - 3000, s]
        Events.alert("internet", s == "router" ? "The router does not answer" : "The internet is gone, the router answers")
      }
    } else if (s == "ok" && _down != null) {
      var sec = ((Sys.ticks - _down[1]) / 1000).round
      Events.alert("internet", "The internet is back after %(Monitor.time(sec))")
      _outages.add([_down[0], sec, _down[2]])
      while (_outages.count > 200) _outages.removeAt(0)
      Store.write("outages.txt", _outages)
      _down = null
    }
    if (Sys.ticks >= _minute) {
      _minute = Sys.ticks + 60000
      var m = _targets.map {|t| t.minute() }.toList
      var best = m.count > 1 ? m[1] : m[0]
      for (x in m.skip(1)) if (x[1] != null && (best[1] == null || x[1] < best[1])) best = x
      _history.add([Sys.time.toString, best[0], best[1] == null ? 0 : best[1], s])
      while (_history.count > 1440) _history.removeAt(0)
      if (Sys.ticks - _saved > 300000) save()
    }
  }
  save() {
    _saved = Sys.ticks
    if (_history.count > 0) Store.write("history.txt", _history.map {|r| [r[0], r[1] == null ? "-" : (r[1] * 10).round / 10, r[2].round, r[3]] })
  }
  static time(sec) { sec < 60 ? "%(sec) s" : (sec < 3600 ? "%((sec / 60).floor) min %(sec % 60) s" : "%((sec / 3600).floor) h %((sec / 60).floor % 60) min") }
}
