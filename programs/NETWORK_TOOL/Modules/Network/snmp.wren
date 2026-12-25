// SNMP: printers, network disks and switches tell about themselves to who asks with the word "public". Only reading.
import "silden" for Net
import "Modules/Core/bytes" for Bytes
import "Modules/Core/text" for Words

class Snmp {
  static part_(type, s) {
    var n = s.bytes.count
    return (n < 128 ? Bytes.make([type, n]) : Bytes.make([type, 130, n >> 8, n & 255])) + s
  }
  static oid_(text) {
    var p = text.split(".").map {|x| Num.fromString(x) }.toList
    var l = [p[0] * 40 + p[1]]
    for (n in p.skip(2)) {
      var b = [n % 128]
      n = (n / 128).floor
      while (n > 0) {
        b.insert(0, 128 + n % 128)
        n = (n / 128).floor
      }
      l.addAll(b)
    }
    return Bytes.make(l)
  }
  static ask(oids, next) {
    var list = ""
    for (o in oids) list = list + part_(48, part_(6, oid_(o)) + "\x05\0")
    var id = Net.random
    return part_(48, "\x02\x01\x01" + part_(4, "public") + part_(next ? 161 : 160, Bytes.make([2, 2, (id >> 8) & 127, id & 255, 2, 1, 0, 2, 1, 0]) + part_(48, list)))
  }
  // [type, where the contents start, where they end] of the piece at i, null when it does not fit
  static at_(b, i) {
    if (i + 2 > b.count) return null
    var n = b[i + 1]
    var a = i + 2
    if (n > 127) {
      var k = n - 128
      if (k > 3 || a + k > b.count) return null
      n = 0
      for (j in 0...k) n = n * 256 + b[a + j]
      a = a + k
    }
    return a + n > b.count ? null : [b[i], a, a + n]
  }
  // the answer: a list of [oid, type, value]; numbers as numbers, the rest as text
  static read(s) {
    var b = s.bytes
    var out = []
    var p = at_(b, 0)
    if (p == null) return out
    p = at_(b, p[1])                                 // version
    if (p != null) p = at_(b, p[2])                  // the word
    if (p != null) p = at_(b, p[2])                  // the answer itself
    if (p == null || p[0] != 162) return out
    p = at_(b, p[1])
    for (i in 0..2) if (p != null) p = at_(b, p[2])  // number, error, place of the error, list
    if (p == null) return out
    var i = p[1]
    while (i < p[2]) {
      var e = at_(b, i)
      var o = e == null ? null : at_(b, e[1])
      var v = o == null ? null : at_(b, o[2])
      if (v == null) break
      var value = null
      if (v[0] == 2 || (v[0] >= 65 && v[0] <= 71)) {
        value = 0
        for (k in v[1]...v[2]) value = value * 256 + b[k]
        if (v[0] == 2 && v[2] > v[1] && b[v[1]] > 127) value = value - 256.pow(v[2] - v[1])
      } else if (v[0] == 4) {
        value = Words.clean(Bytes.text(b, v[1], v[2] - v[1]), 100)
      } else if (v[0] == 64 && v[2] - v[1] == 4) {
        value = "%(b[v[1]]).%(b[v[1] + 1]).%(b[v[1] + 2]).%(b[v[1] + 3])"
      } else if (v[0] == 6) {
        value = oidText_(b, v[1], v[2])
      }
      out.add([oidText_(b, o[1], o[2]), v[0], value])
      i = e[2]
    }
    return out
  }
  static oidText_(b, i, end) {
    if (i >= end) return ""
    var l = ["%((b[i] / 40).floor)", "%(b[i] % 40)"]
    var n = 0
    for (k in i + 1...end) {
      n = n * 128 + b[k] % 128
      if (b[k] < 128) {
        l.add("%(n)")
        n = 0
      }
    }
    return l.join(".")
  }
  static about { ["1.3.6.1.2.1.1.1.0", "1.3.6.1.2.1.1.3.0", "1.3.6.1.2.1.1.4.0", "1.3.6.1.2.1.1.5.0", "1.3.6.1.2.1.1.6.0"] }   // description, hundredths of seconds since the start, who looks after it, name, place
}

// A whole column of a table, one question after the other.
class SnmpColumn {
  construct new(ip, oid, most) {
    _ip = ip
    _oid = oid
    _most = most
    _rows = {}
    ask_(oid)
  }
  ask_(oid) { _p = Net.udp(_ip, 161, Snmp.ask([oid], true), 1500) }
  rows { _rows }                                     // number in the table (as text) -> value
  done {
    if (_over) return true
    if (!_p.done) return false
    var r = _p.ok && _p.answers.count > 0 ? Snmp.read(_p.answers[0][1]) : []
    if (r.count == 0 || !r[0][0].startsWith(_oid + ".") || r[0][2] == null || _rows.count >= _most || _rows.containsKey(r[0][0][_oid.count + 1..-1])) {
      _over = true
      return true
    }
    _rows[r[0][0][_oid.count + 1..-1]] = r[0][2]
    ask_(r[0][0])
    return false
  }
}
