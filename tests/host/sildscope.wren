import "silden" for Screen, Color, Text, Rect
// See sildscope.sh. What the PC would say: 16 threads, Firefox and Steam with the same number
class Sys {
  static set(w) { __w = w }
  static at(n) { __n = n }
  static tab { "SILDSCOPE" }
  static threads { (0...16).map {|i| [i, (i * 37 + __n * (i % 5)) % 101 * (i % 3 == 1 ? 0 : 1)] }.toList }
  static processes {
    var l = [[2, "Steam", "program", 61.2 + __n % 7, 2107 * 1048576, 286800, true], [2, "Firefox", "program", 20 - __n % 9, 1581 * 1048576, 57000, true], [1, "sildenOS", "system", 11.2, 1259 * 1048576, 49200, true], [100, "sildenOS (Linux)", "background", 90 + __n % 30, 0, 3000000, true]]
    for (i in 3...30) l.add([i, "program %(i).wren", i % 2 == 0 ? "program" : "interface", 0, i * 40000, i * 1000, false])
    return l.map {|p| P.new(p) }.toList
  }
  static temperature { 47 }
  static cpusBusy { 9 }
  static memUsed { 4962 * 1048576 }
  static memTotal { 32023 * 1048576 }
  static diskTotal { 32751 * 1048576 }
  static diskFree { 31550 * 1048576 }
  static graphics { __g }
  static graphics=(g) { __g = g }
  static card { null }
  static ticks { 784000 + __n * 1000 }
  static run(s) { __ran = s }
  static ran { __ran }
  static status(c, s) {}
  static scrollLines { 3 }
}
class P {
  construct new(p) { _p = p }
  id { _p[0] }
  name { _p[1] }
  kind { _p[2] }
  cpu { _p[3] }
  memory { _p[4] }
  time { _p[5] }
}
class Tabs { static add(n, t) {} }
class Timer { static every(ms, f) {} }
class K {
  construct new(name, char) {
    _n = name
    _c = char
  }
  name { _n }
  char { _c }
  isChar { _c != "" }
  ctrl { false }
  alt { false }
  isMouse { false }
}
class Test {
  foreign static shown
  foreign static area(x, y, w, h, px, py, pw, ph)
}
//PROGRAM
Sys.at(0)
Sys.graphics = ["NVIDIA", -1, -1, -1, -1]
var show = Fn.new {|w, h|
  var v = Rect.new(0, 0, w, h)
  Test.area(0, 0, w, h, 0, 0, 0, 0)
  sildscope.draw(v)
  System.print("---- %(w) x %(h)")
  System.print(Test.shown.split("\n").map {|l| " " + l }.join("\n"))
}
show.call(140, 44)
for (i in 1..75) {
  Sys.at(i)
  sildscope.look()
}
show.call(140, 44)
Sys.graphics = ["NVIDIA", 51, 38, 12, 30]
show.call(100, 40)
Sys.graphics = ["NVIDIA", 51, 38, -1, 30]
for (w in [72, 78, 79, 90, 120, 154]) for (h in [8, 15, 29, 30, 46]) {
  Test.area(0, 0, w, h, 0, 0, 0, 0)
  sildscope.draw(Rect.new(0, 0, w, h))
}
System.print("ok every size")
Test.area(0, 0, 140, 44, 0, 0, 0, 0)
sildscope.draw(Rect.new(0, 0, 140, 44))
sildscope.key(K.new("n", "n"))
sildscope.key(K.new("home", ""))
for (i in 0...40) {
  if (sildscope.chosen.name == "Steam") break
  sildscope.key(K.new("down", ""))
}
sildscope.key(K.new("k", "k"))
sildscope.key(K.new("y", "y"))
if (Sys.ran != "pkill Steam") Fiber.abort("K stops %(Sys.ran)")
System.print("ok K on Steam stops Steam and not Firefox")
System.print("ALL OK")
