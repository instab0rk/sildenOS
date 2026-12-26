// Who was here when: for every device and day a row of 288 marks, one for each five minutes. "#" here, "." away, " " not watched.
// A file for each day in Data/Networks/<network>/presence, kept for 31 days.
import "silden" for File, Sys
import "Modules/Core/store" for Store

class Presence {
  construct new(discovery) {
    _discovery = discovery
    _days = {}
    _next = 0
  }
  static slots { 288 }
  folder { Store.path("presence") }
  slot { ((Sys.time.hour * 60 + Sys.time.minute) / 5).floor }
  // the days there is something about, the newest first
  days {
    var l = File.list(folder)
    var o = l == null ? [] : l.where {|e| !e.isDir && e.name.endsWith(".txt") }.map {|e| e.name[0...-4] }.toList
    if (!o.contains(Sys.time.date)) o.add(Sys.time.date)
    o.sort {|a, b| before_(b, a) }
    return o
  }
  static num_(day) { Num.fromString(day.replace("-", "")) || 0 }
  before_(a, b) { Presence.num_(a) < Presence.num_(b) }
  // hardware address -> list of 288 marks
  day(date) {
    if (_days.containsKey(date)) return _days[date]
    var m = {}
    var t = File.readSealed(folder + "/" + date + ".txt")
    if (t != null) for (l in t.split("\n")) {
      var p = l.split("\t")
      if (p.count == 2 && p[1].bytes.count == Presence.slots) m[p[0]] = p[1].toList
    }
    if (_days.count > 8) {
      save()
      _days.clear()
    }
    _days[date] = m
    return m
  }
  tick() {
    if (_discovery.rounds == _next) return             // only what a scan has just found counts
    _next = _discovery.rounds
    var date = Sys.time.date
    var at = slot
    var m = day(date)
    for (d in _discovery.devices) {
      var r = m[d.mac]
      if (r == null) {
        if (!d.online) continue
        r = List.filled(Presence.slots, " ")
        m[d.mac] = r
      }
      if (d.online) {
        r[at] = "#"
      } else if (r[at] == " ") {
        r[at] = "."
      }
    }
    if (_tidy == null) tidy_()
    _tidy = true
    save()
  }
  save() {
    if (_discovery.rounds == 0 || !Store.saves) return
    var date = Sys.time.date
    if (!_days.containsKey(date)) return
    File.makeDir(folder)
    var t = []
    for (e in _days[date]) t.add(e.key + "\t" + e.value.join())
    File.writeSealed(folder + "/" + date + ".txt", t.join("\n") + "\n")
  }
  tidy_() {
    var l = days
    while (l.count > 31) File.remove(folder + "/" + l.removeAt(-1) + ".txt")
  }
  // [marks here, marks away, how often it went away, the longest it was away] of one row
  static sum(r) {
    var on = 0
    var off = 0
    var drops = 0
    var longest = 0
    var now = 0
    var before = " "
    for (c in r) {
      if (c == "#") {
        on = on + 1
        now = 0
      } else if (c == ".") {
        off = off + 1
        now = now + 1
        if (before == "#") drops = drops + 1
        longest = longest.max(now)
      }
      if (c != " ") before = c
    }
    return [on, off, drops, longest]
  }
  today(d) {
    var r = day(Sys.time.date)[d.mac]
    return r == null ? null : Presence.sum(r)
  }
  // the last n days: hardware address -> the same four numbers
  board(n) {
    var o = {}
    for (date in days.take(n)) for (e in day(date)) {
      var s = Presence.sum(e.value)
      var t = o[e.key]
      if (t == null) {
        o[e.key] = s
      } else {
        for (i in 0..2) t[i] = t[i] + s[i]
        t[3] = t[3].max(s[3])
      }
    }
    return o
  }
}
