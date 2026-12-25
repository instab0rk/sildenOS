// Reads JSON: maps, lists, text, numbers, true, false and null. What cannot be read gives null.
class Json {
  static read(s) { Json.new_(s).value_(0) }
  // j["a"]["b"][0] without falling over when something is missing: Json.at(j, ["a", "b", 0])
  static at(j, path) {
    for (p in path) {
      if (j is Map) {
        j = p is String ? j[p] : null
      } else if (j is List) {
        j = p is Num && p < j.count ? j[p] : null
      } else {
        return null
      }
    }
    return j
  }
  construct new_(s) {
    _s = s
    _b = s.bytes
    _n = _b.count
    _i = 0
  }
  space_() {
    while (_i < _n && _b[_i] <= 32) _i = _i + 1
  }
  value_(deep) {
    space_()
    if (_i >= _n || deep > 40) return stop_
    var c = _b[_i]
    if (c == 34) return text_()
    if (c == 123 || c == 91) {
      var end = c + 2
      var o = c == 123 ? {} : []
      _i = _i + 1
      while (true) {
        space_()
        if (_i >= _n) return o
        if (_b[_i] == end) {
          _i = _i + 1
          return o
        }
        if (_b[_i] == 44) {
          _i = _i + 1
        } else if (c == 91) {
          o.add(value_(deep + 1))
        } else {
          if (_b[_i] != 34) return stop_
          var k = text_()
          space_()
          if (_i >= _n || _b[_i] != 58) return stop_
          _i = _i + 1
          o[k] = value_(deep + 1)
        }
      }
    }
    var from = _i
    while (_i < _n && _b[_i] > 32 && ![44, 58, 93, 125].contains(_b[_i])) _i = _i + 1
    if (_i == from) return stop_
    var w = _s[from..._i]
    return w == "true" ? true : (w == "false" ? false : (w == "null" ? null : Num.fromString(w)))
  }
  stop_ {
    _i = _n
    return null
  }
  text_() {
    _i = _i + 1
    var parts = []
    var from = _i
    while (_i < _n && _b[_i] != 34) {
      if (_b[_i] == 92 && _i + 1 < _n) {
        if (_i > from) parts.add(_s[from..._i])
        var c = _b[_i + 1]
        _i = _i + 2
        if (c == 117 && _i + 4 <= _n) {
          var v = 0
          for (k in 0..3) v = v * 16 + (_b[_i + k] > 57 ? (_b[_i + k] % 32 + 9) % 16 : _b[_i + k] % 16)
          _i = _i + 4
          parts.add(v < 32 || (v >= 55296 && v < 57344) ? " " : String.fromCodePoint(v))
        } else {
          parts.add([110, 114, 116, 98, 102].contains(c) ? " " : String.fromByte(c))
        }
        from = _i
      } else {
        _i = _i + 1
      }
    }
    if (_i > from) parts.add(_s[from..._i])
    _i = _i + 1
    return parts.join()
  }
}
