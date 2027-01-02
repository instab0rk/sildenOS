#!/usr/bin/env python3
"""The PROGRAMS window, the search window and the top bar (src/live) with a pretended screen and a pretended PC: what they show, and that nothing is uninstalled without a yes.   tests/host/programs_test.py"""
import pathlib, re, subprocess, tempfile
R = pathlib.Path(__file__).resolve().parents[2]; D = pathlib.Path(tempfile.mkdtemp()); (D/'home').mkdir()
live = lambda n: re.sub(r'^import [^\n]*(?:,\s*\n[^\n]*)*\n', '', (R/'src/live'/n).read_text(), flags=re.M)
sil = (R/'src/kernel/silden.wren').read_text(); cls = lambda n: re.search(r'^class %s\b.*?^}\n' % n, sil, re.S | re.M)[0]
STUB = r'''
class Grid {
  static new_(w, h) {
    __w = w
    __h = h
    __g = List.filled(w * h, " ")
    __hot = []
  }
  static w { __w }
  static h { __h }
  static set(x, y, c) {
    if (x >= __w) return                             // cut off, as in the kernel
    if (x < 0 || y < 0 || y >= __h) Fiber.abort("outside of the screen: %(x),%(y)")
    __g[y * __w + x] = c
  }
  static row(y) { __g[y * __w...(y + 1) * __w].join("") }
  static all { (0...__h).map {|y| row(y) }.join("\n") }
  static hot { __hot }
}
class Color {
  static text { 1 }
  static sub { 2 }
  static hi { 3 }
  static back { 4 }
  static node { 5 }
  static ok { 6 }
  static gw { 7 }
  static bad { 8 }
  static line { 9 }
  static input { 10 }
  static pc { 11 }
  static ink(c) { "" }
}
class Screen {
  static cols { Grid.w }
  static rows { Grid.h }
  static clear(r) { fill(r.x, r.y, r.w, r.h, " ", 0, 0) }
  static fill(x, y, w, h, c, f, b) {
    for (j in 0...h) for (i in 0...w) Grid.set(x + i, y + j, c)
  }
  static put(x, y, c, f, b) { Grid.set(x, y, c) }
  static text(x, y, f, b, s) {
    for (c in s) {
      Grid.set(x, y, c)
      x = x + 1
    }
    return x
  }
  static text(x, y, f, s) { text(x, y, f, 0, s) }
  static box(x, y, w, h, f, b, t) { text(x + 1, y, f, t == null ? "" : t) }
  static box(r, f, t) {}
  static hotspot(x, y, w, h, n) { Grid.hot.add([x, y, n]) }
  static icon(x, y, n) { true }
  static view { __v }
  static view=(v) { __v = v }
}
class Did {
  static list {
    if (__l == null) __l = []
    return __l
  }
  static take {
    var l = list.join("; ")
    __l = []
    return l
  }
}
class Sys {
  static ticks {
    __t = (__t || 0) + 5000
    return __t
  }
  static run(c) { Did.list.add(c) }
  static status(c, s) { Did.list.add("says " + s) }
  static log(s) {}
  static edit(p) { Did.list.add("edit " + p) }
  static mouseY { __my || 0 }
  static mouseY=(v) { __my = v }
  static mouseX { __mx || 0 }
  static mouseX=(v) { __mx = v }
  static dragX { __dx || 0 }
  static dragY { __dy || 0 }
  static drag(x, y) {
    __dx = x
    __dy = y
  }
  static touch { false }
  static scrollLines { 3 }
  static tabs { ["TERMINAL", "FILES", "WEB", "STEAM"] }
  static goTab(t) { Did.list.add("tab " + t) }
  static openFirefox() { Did.list.add("firefox") }
  static firefoxTab { true }
  static tab { "TERMINAL" }
  static tiles { 2 }
  static time { "2027-01-02  12:00:00" }
  static unread { 0 }
  static battery { null }
  static temperature { 40 }
  static card { null }
  static memTotal { 100 }
  static memUsed { 10 }
  static cpuUsage { 5 }
  static volume { 70 }
  static bluetooth { 1 }
  static apps { [["steam", false], ["discord", true]] }
  static listens { 0 }
  static testLink { 0 }
  static claudeActive { 0 }
  static link { [2, "WI-FI", 80] }
  static user { "someone" }
  static workspace(i) { i == 1 ? 2 : (i == 3 ? 1 : 0) }
  static statusText { "Something has been said" }
  static statusAge { 100 }
  static statusColor { 1 }
  static windows { __ws }
  static windows=(v) { __ws = v }
  static cursorShown { true }
  static copy(t) { __clip = t }
  static clipboard { __clip || "" }
}
class Later { static run(c) { Did.list.add(c) } }
class Setting {
  static change(c, s) { Did.list.add(c) }
  static get(n) { __top || "edges" }
  static on(n) { n == "steam-boot" }
  static top=(v) { __top = v }
}
class Entry_ {
  construct new(n, d) {
    _n = n
    _d = d
  }
  name { _n }
  isDir { _d }
}
class File {
  static list(p) { p == "/home/programs" ? [Entry_.new("SILDSCOPE", true), Entry_.new("built-in", true)] : [Entry_.new("snake.wren", false)] }
  static exists(p) { p.contains("SILDSCOPE/main.wren") ? 1 : 0 }
  static read(p) { "#2\nSILDSCOPE\n" }
  static read(p, n) { "// SILDSCOPE: what runs\nx" }
}
class Programs {
  static scanned { __s == true }
  static scan() {
    __s = true
    return 42
  }
  static names { ["SILDSCOPE"] }
  static running { ["SILDSCOPE"] }
  static apps {
    var l = [["discord", "Discord", "program", true], ["firefox", "Firefox", "program", false], ["steam", "Steam", "program", false], ["file:/home/apps/tool", "tool", "linux program", false], ["game:11", "Small Game", "game", false]]
    for (i in 1..40) l.add(["game:%(100 + i)", "Game number %(i)", "game away", false])
    return l
  }
}
class Tabs {
  static add(n, t) { __t = t }
  static it { __t }
  static panel { 0 }
}
class Interface {
  static set(u) { __u = u }
  static it { __u }
}
class K {
  construct new(n, c) {
    _n = n
    _c = c
  }
  name { _n }
  char { _c }
  ctrl { false }
  isMouse { _n == "click" || _n == "doubleclick" || _n == "wheelup" || _n == "wheeldown" }
}
class Z {
  construct new(n, s) {
    _n = n
    _s = s
  }
  name { _n }
  char { "" }
  shift { _s }
}
class T {
  static see(w, ok) {
    System.print((ok ? "ok   " : "FAIL ") + w)
  }
}
'''
text = cls('Text'); rect = cls('Rect')
def go(name, src, test):
    (D/'t.wren').write_text(STUB + text_ + rect + src + test); r = subprocess.run([D/'run', D, D/'t.wren', D/'home'], capture_output=True, text=True, timeout=50); o = r.stdout + r.stderr; print(f'-- {name}'); print('\n'.join(l for l in o.split('\n') if l.strip())); return 'FAIL' not in o and 'ERROR' not in o and 'ok ' in o
subprocess.run(['gcc', '-w', '-O1', '-DWREN_OPT_META=0', '-DWREN_OPT_RANDOM=0', '-I' + str(R/'src/vendor/wren'), '-o', D/'run', R/'tests/host/network_tool.c', *map(str, (R/'src/vendor/wren').glob('wren_*.c')), '-lm'], check=True)
text_ = re.sub(r'  foreign static lower\([^\n]*\n', '  static lower(s) { s.codePoints.map {|c| String.fromCodePoint(c >= 65 && c <= 90 ? c + 32 : c) }.join("") }\n', text)
good = go('PROGRAMS', live('programs.wren'), r'''
Grid.new_(120, 40)
var v = Rect.new(0, 1, 120, 38)
Screen.view = v
var p = Tabs.it
var key = Fn.new {|n, c| p.key(K.new(n, c)) }
p.draw(v)
var s = Grid.all
T.see("it looks for programs by itself the first time", Programs.scanned)
T.see("the sections", s.contains("PROGRAMS") && s.contains("IN /home/programs") && s.contains("FOR LINUX") && s.contains("GAMES IN STEAM"))
T.see("what runs has a dot", s.contains("● Discord") && s.contains("● SILDSCOPE") && !s.contains("● Steam"))
key.call("", "u")
T.see("what runs is not uninstalled", Did.take.contains("is running"))
key.call("down", "")
key.call("down", "")
p.draw(v)
T.see("what starts with the PC says so", Grid.all.split("\n").any {|l| l.contains("Steam") && l.contains("with the PC  ") } && !Grid.all.split("\n").any {|l| l.contains("Discord") && l.contains("with the PC  ") })
key.call("", "b")
T.see("B: Steam does not any more", Did.take == "programs boot steam off")
key.call("", "u")
p.draw(v)
T.see("the question", Grid.all.contains("Are you sure you want to uninstall Steam?") && Grid.all.contains("saved games"))
T.see("nothing has happened yet", Did.take == "")
key.call("enter", "")
p.draw(v)
T.see("Enter is no yes", Did.take == "" && !Grid.all.contains("Are you sure"))
key.call("", "u")
key.call("", "n")
T.see("nor is N", Did.take == "")
key.call("", "u")
key.call("", "y")
T.see("Y uninstalls that one", Did.take == "programs uninstall \"steam\" yes")
key.call("enter", "")
T.see("Enter opens", Did.take == "programs start \"steam\"")
key.call("down", "")
key.call("enter", "")
T.see("one of /home/programs", Did.take == "programs open \"SILDSCOPE\"")
for (i in 1..60) {
  key.call("down", "")
  p.draw(v)
}
T.see("the last one is in sight", Grid.all.contains("Game number 40"))
key.call("", "u")
T.see("a game on another drive stays", Did.take.contains("only reads"))
for (i in 1..60) key.call("wheelup", "")
p.draw(v)
T.see("the wheel goes to the top", Grid.row(2).contains("PROGRAMS"))
Sys.mouseY = 3
key.call("doubleclick", "")
T.see("a double click opens what is under it", Did.take == "programs start \"discord\"")
Grid.new_(40, 12)
for (i in 1..50) {
  key.call("down", "")
  p.draw(Rect.new(0, 1, 40, 10))
}
T.see("a small window too", true)
''')
m = re.search(r'^class Search\b.*?^}\n', sil, re.S | re.M)[0]
i = live('search.wren'); find = i[i.index('class Hit {'):i.index('class SearchWindow')] + 'class S {\n  construct new(q) {\n    _input = Q.new(q)\n    _more = []\n    _small = []\n    _programs = Programs.names\n    _running = Programs.running\n    _apps = Programs.apps\n  }\n' + i[i.index('  // everything that fits, the best first'):i.index('  draw(view) {')] + '}\n'
good &= go('SEARCH', r'''
class Q {
  construct new(t) { _t = t }
  text { _t }
}
class Sum { static of(q) { null } }
class Commands { static has(c) { c == "steam" || c == "discord" } }
class Settings {
  static all { [] }
}
class Search {
  static fits(q, n) { q == "" ? 0 : (Text.lower(n).startsWith(Text.lower(q)) ? 0 : (Text.lower(n).contains(Text.lower(q)) ? 1 : -1)) }
  static files(q, n) { [["/home/.steam/", 7, 0], ["/home/.discord/", 7, 0]] }
}
''' + find, r'''
for (w in ["steam", "Steam", "dis", "discord", "fire"]) {
  var h = S.new(w).find()
  T.see("%(w): %(h[0].name), a %(h[0].note)", h[0].kind == "program" && h[0].name == { "steam": "Steam", "Steam": "Steam", "dis": "Discord", "discord": "Discord", "fire": "Firefox" }[w] && h.count {|x| x.name == "FIREFOX" || x.name == "STEAM" } == 0)
}
S.new("steam").find()[0].open()
T.see("it opens", Did.take == "programs start \"steam\"")
T.see("a game", S.new("small g").find()[0].note == "game in Steam")
T.see("nothing typed: no list of games", S.new("").find().count {|x| x.name.startsWith("Game") } == 0)
''')
good &= go('TOP BAR', live('ui.wren').replace('import', '//'), r'''
Grid.new_(465, 20)
Interface.it.draw()
var a = Grid.row(0)
T.see("at the edges", a.startsWith(" sildenOS //") && a.trimEnd().count > 460)
T.see("not in the middle", a[150...200].trim() == "")
Setting.top = "centered"
Interface.it.draw()
a = Grid.row(0)
T.see("in the middle", a[0...132].trim() == "" && a[133..-1].startsWith("sildenOS //") && a.trimEnd().codePoints.count <= 334 && a.contains("2027"))
Grid.new_(160, 20)
Interface.it.draw()
T.see("a screen that is not wide stays as it was", Grid.row(0).startsWith(" sildenOS //"))
''')
m = live('menus.wren'); m = m[m.index('class ShareWindow'):m.index('Windows.add("shortcuts"')]
good &= go('SHARE A SCREEN', '''
class Screens { static all { [["DELL", 5120, 1440, true, true, true, 0, 0, ""], ["LG", 1920, 1080, false, false, true, 0, 0, ""]] } }
class Windows {
  static add(n, w) { __w = w }
  static it { __w }
  static close() { Did.list.add("closed") }
}
''' + cls('Window') + m, r'''
Grid.new_(160, 40)
var w = Windows.it
w.open("")
w.draw(Rect.new(0, 0, 160, 40))
T.see("both screens, and none", Grid.all.contains("> Screen 1   DELL   5120x1440   this one") && Grid.all.contains("Screen 2   LG   1920x1080") && Grid.all.contains("None"))
T.see("nothing is shared by opening it", Did.take == "")
w.key(K.new("down", ""))
w.key(K.new("enter", ""))
T.see("Enter shares the chosen one", Did.take == "share screen 2")
w.key(K.new("down", ""))
w.key(K.new("enter", ""))
T.see("None only closes", Did.take == "closed")
''')
good &= go('LIGHTS', '''
class Lights {
  static state { [__s || 0, "IT5711-GIGABYTE"] }
  static state=(v) { __s = v }
  static zones { [["ARGB 1", "static", "ff0000", 5, 100, 43, 1, [8, 8, 27]], ["ARGB 2", "wave", "0040ff", 5, 50, 30, 2, []], ["ARGB 3", "static", "123456", 5, 100, 0, 0, []], ["LED strip", "off", "ff0000", 5, 100, -1, 0, []]] }
  static theme { false }
  static walk { [1, 30] }
  static keyboard { __k || 100 }
  static keyboard=(v) { __k = v }
}
class Windows {
  static add(n, w, t) { __w = w }
  static it { __w }
}
''' + cls('Window') + live('lights.wren')[live('lights.wren').index('class LightsWindow'):], r'''
Grid.new_(160, 40)
var w = Windows.it
var key = Fn.new {|n, c| w.key(K.new(n, c)) }
var draw = Fn.new { w.draw(Rect.new(0, 0, 160, 40)) }
w.open("")
draw.call()
T.see("what each has, and who says how many", Grid.all.contains("43 LEDs, found: 8 + 8 + 27") && Grid.all.contains("30 LEDs, measured") && Grid.all.contains("LEDs: not known yet") && Grid.all.contains("one colour for all of it") && Grid.all.contains("123456"))
T.see("opening it changes nothing", Did.take == "")
key.call("right", "")
T.see("an effect for all", Did.take == "lights all fade")
key.call("down", "")
key.call("down", "")
key.call("", "c")
T.see("the next colour for one of them", Did.take == "lights 2 wave 8000ff")
key.call("", "-")
T.see("darker", Did.take == "lights 2 bright 40")
draw.call()
var lines = Grid.all.split("\n")
var y = (0...40).where {|i| lines[i].contains("brightness  ") }.toList[0]
T.see("three sliders", lines[y].contains("●") && lines[y].contains("50\%") && lines[y + 1].contains("speed") && lines[y + 2].contains("keyboard") && lines[y + 2].contains("100\%"))
var left = 56
Sys.drag(left + 10, y)
Sys.mouseX = left
Sys.mouseY = y
key.call("drag", "")
Sys.mouseX = left + 43
key.call("drag", "")
key.call("drop", "")
T.see("  the mouse takes one along, from end to end", Did.take == "lights 2 bright 0; lights 2 bright 100; lights 2 bright 100")
Sys.mouseY = y + 2
Sys.mouseX = left
key.call("click", "")
Sys.mouseX = left + 500
key.call("drag", "")
T.see("  a click sets it, and one that began elsewhere is not taken twice", Did.take.startsWith("led keyboard 0"))
key.call("drop", "")
Did.take
Sys.mouseX = left + 20
key.call("wheeldown", "")
T.see("  the wheel too", Did.take == "led keyboard 95")
Lights.keyboard = -1
draw.call()
T.see("no keyboard with lights: no slider for it", !Grid.all.contains("keyboard"))
key.call("", "a")
key.call("", "m")
T.see("asking and measuring", Did.take == "lights scan; lights walk 2")
Lights.state = 2
draw.call()
T.see("the window for measuring", Grid.all.contains("HOW MANY LEDS?") && Grid.all.contains("LED 30"))
key.call("pagedown", "")
key.call("right", "")
key.call("enter", "")
key.call("escape", "")
T.see("  moves, and ends", Did.take == "lights walk 2 20; lights walk 2 31; lights walk ok; lights walk off")
Lights.state = -1
draw.call()
T.see("no chip: it says so", Grid.all.contains("No lights"))
''')
good &= go('ALT+TAB', '''
class Screens { static all { [["Ultrawide", 5120, 1440, true, true], ["Small", 1920, 1080, false, false]] } }
class Windows {
  static add(n, w) { __w = w }
  static it { __w }
  static close() { __c = true }
  static closed {
    var c = __c
    __c = false
    return c
  }
}
''' + cls('Window') + live('switch.wren'), r'''
Sys.windows = [["Terminal 2", 0, 0, 1, 4, 0, 0, 1000, 1000, 50], ["WEB", 1, 0, 1, 1, 0, 0, 1000, 1000, 20], ["How They Built the Pyramids", 3, 0, 1, 1, 0, 0, 1000, 1000, 49], ["DISCORD", 120, 1, 1, 3, 0, 0, 500, 1000, 40], ["Terminal 1", 133, 1, 2, 0, 500, 0, 500, 1000, 10]]
Grid.new_(200, 50)
var w = Windows.it
var key = Fn.new {|n, shift| w.key(Z.new(n, shift)) }
var draw = Fn.new { w.draw(Rect.new(0, 0, 200, 50)) }
w.open("")
draw.call()
var s = Grid.all
T.see("all windows, with screen and workspace", s.contains("> How They Built the Pyramids") && s.contains("screen 1, workspace 1, behind another one") && s.contains("screen 2, workspace 2") && s.contains("screen 2, workspace 1, in front"))
T.see("a map of each screen", s.contains("1: workspace 1") && s.contains("2: workspace 1"))
key.call("enter", false)
T.see("letting go at once: the window used before this one", Did.take == "windows go 3" && Windows.closed)
w.open("")
key.call("tab", false)
key.call("tab", false)
draw.call()
T.see("Tab goes on, and the map shows the chosen one's workspace", Grid.all.contains("> WEB"))
key.call("tab", false)
draw.call()
T.see("  also on the other screen", Grid.all.contains("> Terminal 1") && Grid.all.contains("2: workspace 2"))
key.call("tab", false)
key.call("tab", true)
key.call("enter", false)
T.see("round, and back with Shift", Did.take == "windows go 133")
w.open("back")
key.call("enter", false)
T.see("Alt+Shift+Tab begins at the end", Did.take == "windows go 133")
w.open("")
draw.call()
var lines = Grid.all.split("\n")
Sys.mouseY = (0...50).where {|i| lines[i].contains("DISCORD") }.toList[0]
Sys.mouseX = 60
key.call("click", false)
T.see("a click in the list", Did.take == "windows go 120")
var m = (0...50).where {|i| lines[i].contains("2: workspace 1") }.toList[0]
Sys.mouseY = m + 3
Sys.mouseX = 105
key.call("click", false)
T.see("a click on the map", Did.take == "windows go 120")
Grid.new_(60, 20)
w.open("")
draw.call()
T.see("a small screen", true)
Sys.windows = []
w.open("")
draw.call()
key.call("enter", false)
T.see("nothing open", Windows.closed && Did.take == "")
''')
_c = (R/'src/live/config.wren').read_text()
good &= go('COLOURS OF A THEME', 'class Config {\n' + _c[_c.index('  static color(s) {'):_c.index('  static themes_() {')] + '}\n', r'''
T.see("#40ff80, as the manual has it", Config.color("#40ff80") == 0x40ff80 && Config.color("FFB000") == 0xffb000 && Config.color("#000000") == 0)
T.see("what is none", Config.color("#40ff8") == null && Config.color("#40ff8g") == null && Config.color("0x40ff") == null && Config.color("") == null)
''')
# strtod of sildenOS (src/lib/lib.c) knows no hex, the one of this PC does: so a test here would not notice
_x = [str(f.relative_to(R)) for d in ('src/live', 'src/kernel', 'src/config', 'programs') for f in (R/d).rglob('*.wren') if 'fromString("0x' in re.sub(r'//.*', '', f.read_text())]
print('ok   nothing leans on hex in Num.fromString' if not _x else f'FAIL hex in Num.fromString: {_x}'); good &= not _x
good &= go('THE FIELD', cls('Input') + r'''
class X {
  construct new(n, c, ctrl, shift) {
    _n = n
    _c = c
    _ctrl = ctrl
    _shift = shift
  }
  name { _n }
  char { _c }
  ctrl { _ctrl }
  shift { _shift }
  alt { false }
  isChar { _c != "" }
}
''', r'''
Grid.new_(60, 5)
var f = Input.new(30)
var type = Fn.new {|t|
  for (c in t) f.key(X.new("", c, false, false))
}
var k = Fn.new {|n, ctrl, shift| f.key(X.new(n, "", ctrl, shift)) }
var c = Fn.new {|l| f.key(X.new("", l, true, false)) }
type.call("one dog truck")
T.see("typing", f.text == "one dog truck" && f.cursor == 13)
k.call("left", true, true)
T.see("Ctrl+Shift+Left marks a word", f.selected == "truck")
type.call("x")
T.see("  and what is typed takes its place", f.text == "one dog x")
k.call("backspace", true, false)
k.call("backspace", true, false)
T.see("Ctrl+Backspace: a word each", f.text == "one ")
c.call("a")
T.see("Ctrl+A", f.selected == "one ")
T.see("Ctrl+C copies", c.call("c") && Sys.clipboard == "one " && f.text == "one ")
k.call("end", false, false)
T.see("nothing marked: Ctrl+C is not for it", !c.call("c"))
f.key(X.new("paste", "", false, false))
T.see("paste", f.text == "one one ")
k.call("home", false, false)
k.call("right", true, true)
k.call("delete", false, false)
T.see("Ctrl+Shift+Right, Del", f.text == "one " && f.cursor == 0)
k.call("delete", true, false)
T.see("Ctrl+Del", f.text == "")
type.call("abcd")
k.call("left", false, true)
k.call("left", false, true)
k.call("left", false, false)
type.call("-")
T.see("an arrow goes to the beginning of what is marked", f.text == "ab-cd")
c.call("a")
c.call("x")
T.see("Ctrl+X", f.text == "" && Sys.clipboard == "ab-cd")
type.call("æøå blåbær")
k.call("left", true, true)
T.see("letters of other languages are one each", f.selected == "blåbær")
f.text = "0123456789abcdefghijklmnopqrstuvwxyz"
f.draw(3, 1, 10, 1, 2)
T.see("what is too long goes out at the left", Grid.row(1).contains("rstuvwxyz"))
k.call("home", false, false)
f.draw(3, 1, 10, 1, 2)
T.see("  and comes back", Grid.row(1).contains("0123456789"))
f.text = ""
type.call("0123456789012345678901234567890123456789")
T.see("not more than fits", f.text.count == 30)
''')
print('ALL PASSED' if good else 'FAILED'); raise SystemExit(not good)
