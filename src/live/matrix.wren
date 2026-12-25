// Falling characters in the colours of the current theme: type "matrix". Any key stops it.
import "silden" for Screen, Sys, Color, Commands

class Rain {
  construct new() {
    _seed = Sys.ticks % 9973 + 1
    _w = Screen.cols
    _h = Screen.rows
    _y = []
    _speed = []
    for (x in 0..._w) {
      _y.add(-(next % _h))
      _speed.add(1 + next % 2)
    }
  }

  // a small random number generator
  next {
    _seed = (_seed * 1103515245 + 12345) % 2147483648
    return (_seed / 65536).floor
  }

  glyph { String.fromCodePoint(33 + next % 90) }

  step() {
    var x = 0
    while (x < _w) {
      for (i in 0..._speed[x]) {
        var y = _y[x]
        Screen.put(x, y, glyph, Color.hi, Color.back)
        Screen.put(x, y - 1, glyph, Color.text, Color.back)
        Screen.put(x, y - (_h / 4).floor, glyph, Color.line, Color.back)
        Screen.put(x, y - (_h / 2).floor, " ", Color.text, Color.back)
        _y[x] = y + 1
      }
      if (_y[x] > _h * 3 / 2) {
        _y[x] = -(next % 20)
        _speed[x] = 1 + next % 2
      }
      x = x + 2
    }
  }
}

Commands.add("matrix", "falling characters; any key stops") {|args|
  var rain = Rain.new()
  Screen.fill(0, 0, Screen.cols, Screen.rows, " ", Color.text, Color.back)
  while (Sys.key(30) == null) {
    rain.step()
    Screen.flush()
  }
  Screen.redraw()
}
