// The speed of the connection: several downloads at once, then several uploads, measured at the network card.
import "silden" for Net, Sys
import "Modules/Core/store" for Store, Events

class Speed {
  construct new() {
    _phase = ""
    _graph = []
    _error = ""
    _results = []
  }
  phase { _phase }                                   // "", "answer time", "download", "upload"
  graph { _graph }
  error { _error }
  down { _down }
  up { _up }
  idle { _idle }
  loaded { _loaded }
  results { _results }                               // [time, down, up, idle ms, loaded ms], bits a second
  now { _now }
  load() { _results = Store.read("speed.txt").where {|r| r.count == 5 }.map {|r| [r[0]] + r.skip(1).map {|x| Num.fromString(x) }.toList }.toList }
  start() {
    if (_phase != "") return
    _phase = "answer time"
    _error = ""
    _graph = []
    _down = null
    _up = null
    _idle = null
    _loaded = null
    _pings = []
    _times = []
    _until = Sys.ticks + 2000
    _next = 0
    _work = []
  }
  stop() {
    if (_work != null) for (w in _work) w.cancel()
    _work = []
    _phase = ""
  }
  begin_(phase) {
    _phase = phase
    _begin = Sys.ticks
    _until = _begin + 9000
    _sample = _begin
    _bytes = count_()
    _first = null
    if (phase == "upload" && _data == null) {          // 1 MB, made by doubling
      _data = "SildenOS"
      for (i in 0...17) _data = _data + _data
    }
    _failed = 0
    _loadTimes = []
    _done = 0
  }
  count_() { _phase == "upload" ? Net.info.sent : Net.info.received }
  fetch_() { _phase == "upload" ? Net.post(Store.get("speed") + "/__up", _data) : Net.measure(Store.get("speed") + "/__down?bytes=10000000") }
  tick() {
    if (_phase == "") return
    if (Sys.ticks >= _next) {
      _next = Sys.ticks + 250
      _pings.add(Net.ping(Store.get("targets").split(" ")[0], 1000))
    }
    var left = []
    for (p in _pings) {
      if (!p.done) {
        left.add(p)
      } else if (p.ok) {
        (_phase == "answer time" ? _times : _loadTimes).add(p.ms)
      }
    }
    _pings = left
    if (_phase == "answer time") {
      if (Sys.ticks < _until) return
      _idle = Speed.middle(_times)
      begin_("download")
    }
    var going = []
    for (w in _work) {
      if (!w.done) {
        going.add(w)
      } else if (w.ok) {
        _done = _done + 1
      } else {
        _failed = _failed + 1
        _error = w.error != "" ? w.error : "the server answered %(w.status)"
      }
    }
    _work = going
    if (_failed > 3 && _done == 0) {
      stop()
      return
    }
    while (_work.count < 6 && Sys.ticks < _until) _work.add(fetch_())
    var t = Sys.ticks
    if (t - _sample >= 250) {
      var b = count_()
      _now = (b - _bytes) * 8000 / (t - _sample)
      _graph.add(_now)
      if (_first == null && t - _begin > 2000) _first = [t, b]    // the first two seconds are for getting going
      _bytes = b
      _sample = t
    }
    if (t >= _until) {
      var speed = _first == null || t == _first[0] ? 0 : (count_() - _first[1]) * 8000 / (t - _first[0])
      for (w in _work) w.cancel()
      _work = []
      if (_phase == "download") {
        _down = speed
        _loaded = Speed.middle(_loadTimes)
        begin_("upload")
      } else {
        _up = speed
        _phase = ""
        _error = ""
        var r = [Sys.time.toString, _down.round, _up.round, _idle == null ? 0 : _idle.round, _loaded == null ? 0 : _loaded.round]
        _results.add(r)
        while (_results.count > 200) _results.removeAt(0)
        Store.write("speed.txt", _results)
        Events.add("speed", "Speed test: %((_down / 100000).round / 10) Mbit/s down, %((_up / 100000).round / 10) Mbit/s up")
      }
    }
  }
  static middle(l) {
    if (l.count == 0) return null
    l = l.toList
    l.sort()
    return l[(l.count / 2).floor]
  }
}
