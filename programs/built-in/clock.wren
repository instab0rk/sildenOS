// A big clock: type "clock". Any key goes back.
import "silden" for Screen, Sys, Color, Rect, Commands

class BigClock {
  static digits {
    return ["####.##.##.####", ".#.##..#..#.###", "###..#####..###", "###..#.##..####", "#.##.####..#..#",
            "####..###..####", "####..####.####", "###..#..#..#..#", "####.#####.####", "####.####..####", "....#.....#...."]
  }

  static draw(r) {
    var t = Sys.time.clock
    var sx = r.w >= 110 ? 4 : 2
    var sy = (sx / 2).floor
    var px = r.x + ((r.w - 8 * 4 * sx) / 2).floor
    var py = r.y + ((r.h - 5 * sy) / 2).floor
    Screen.clear(r)
    var i = 0
    for (c in t) {
      var d = digits[c == ":" ? 10 : Num.fromString(c)]
      for (y in 0...5) {
        for (x in 0...3) {
          if (d[y * 3 + x] == "#") Screen.fill(px + (i * 4 + x) * sx, py + y * sy, sx, sy, "█", i > 5 ? Color.sub : Color.text, Color.back)
        }
      }
      i = i + 1
    }
    Screen.text(r.x + ((r.w - 10) / 2).floor, py + 5 * sy + 2, Color.pc, Sys.time.date)
  }
}

Commands.add("clock", "a big clock; any key goes back") {|args|
  var k = null
  while (k == null) {
    BigClock.draw(Rect.new(0, 0, Screen.cols, Screen.rows))
    Screen.flush()
    k = Sys.key(250)
  }
  Screen.redraw()
}
