// The way to an address, step by step: every router on it answers when a packet's time to live runs out there.
import "silden" for Net, Sys
import "Modules/Network/dns" for Lookup, Dns

class Hop {
  construct new(n) {
    _n = n
    _ip = null
    _name = ""
    _times = []
    _sent = 0
    _got = 0
  }
  n { _n }
  ip { _ip }
  name { _name }
  times { _times }
  sent { _sent }
  loss { _sent == 0 ? 0 : (_sent - _got) * 100 / _sent }
  average { _got == 0 ? null : _sum / _got }
  best { _best }
  worst { _worst }
  add(p, dns) {
    _sent = _sent + 1
    if (p.what == "ok" || p.what == "expired" || p.what == "unreachable") {
      _got = _got + 1
      _sum = (_sum || 0) + p.ms
      _best = _best == null ? p.ms : _best.min(p.ms)
      _worst = _worst == null ? p.ms : _worst.max(p.ms)
      _times.add(p.ms)
      if (_ip != p.from) {
        _ip = p.from
        _ask = Lookup.new(dns, Dns.reverse(_ip), 12)
      }
    } else {
      _times.add(null)
    }
    if (_times.count > 60) _times.removeAt(0)
  }
  tick() {
    if (_ask != null && _ask.done) {
      _name = _ask.value || ""
      _ask = null
    }
  }
}

class Path {
  construct new() {
    _hops = []
    _on = false
    _error = ""
  }
  hops { _hops }
  on { _on }
  error { _error }
  target { _target }
  rounds { _round }
  // where: an address or a name
  start(where, dns) {
    _target = where
    _dns = dns
    _hops = []
    _length = 30
    _round = 0
    _open = []
    _next = 0
    _on = true
    _error = ""
    _ip = null
    _find = Lookup.new(dns, where, 1)
    if (where.split(".").count == 4 && where.split(".").all {|x| Num.fromString(x) != null }) {
      _ip = where
      _find = null
    }
  }
  stop() { _on = false }
  tick() {
    for (h in _hops) h.tick()
    if (_find != null && _find.done) {
      _ip = _find.value
      if (_ip == null) {
        _error = "There is no address for %(_target): %(_find.error)"
        _on = false
      }
      _find = null
    }
    if (_open == null) return
    if (_open.count > 0) {
      var end = _length
      for (o in _open) {
        if (!o[1].done) return
        if (o[1].what == "ok" || o[1].what == "unreachable") end = end.min(o[0])
      }
      for (o in _open) {
        if (o[0] > end) continue
        while (_hops.count < o[0]) _hops.add(Hop.new(_hops.count + 1))
        _hops[o[0] - 1].add(o[1], _dns)
      }
      if (end < _length) _length = end
      if (_length == 30) {                             // nobody at the end: the last one that answered, and one more
        var last = 0
        for (h in _hops) if (h.ip != null) last = h.n
        while (_hops.count > last + 1) _hops.removeAt(-1)
      }
      _open = []
      _round = _round + 1
    }
    if (_on && _ip != null && Sys.ticks >= _next && _open.count == 0) {
      _next = Sys.ticks + 2000
      _open = (1.._length).map {|i| [i, Net.ping(_ip, i, 1500)] }.toList
    }
  }
}
